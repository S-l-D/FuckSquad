//! Solution metadata and storage orchestration.

use crate::dao::solution_dao::SolutionDao;
use crate::dao::{connection, query_error};
use crate::entity::solution::Solution;
use crate::logic::solution_files::SolutionFiles;
use actix_web::web;
use common::config::app_data::AppData;
use common::model::status_message::StatusMessage;
use std::collections::HashMap;
use std::sync::{Arc, Mutex, OnceLock, Weak};
use tetrislib::dto::model::Layout;
use uuid::Uuid;

/// Operations on solution records and their layouts.
pub struct SolutionLogic;

static UPLOAD_LOCKS: OnceLock<Mutex<HashMap<Uuid, Weak<Mutex<()>>>>> = OnceLock::new();

fn upload_lock(id: Uuid) -> Arc<Mutex<()>> {
    let locks = UPLOAD_LOCKS.get_or_init(|| Mutex::new(HashMap::new()));
    let mut locks = locks
        .lock()
        .unwrap_or_else(|poisoned| poisoned.into_inner());
    locks.retain(|_, lock| lock.strong_count() > 0);
    if let Some(lock) = locks.get(&id).and_then(Weak::upgrade) {
        return lock;
    }
    let lock = Arc::new(Mutex::new(()));
    locks.insert(id, Arc::downgrade(&lock));
    lock
}

impl SolutionLogic {
    /// Provisions storage and creates a solution under an active project.
    pub fn create(
        app: web::Data<AppData>,
        mut entity: Solution,
    ) -> Result<Solution, StatusMessage> {
        let conn = connection(&app)?;
        let files = SolutionFiles::default();
        let id = entity.uuid;
        files.create(id)?;
        entity.input_path = files.source(id).to_string_lossy().into_owned();
        let result = SolutionDao::create_active(conn, &entity)
            .map_err(|error| query_error("Cannot create solution", error))
            .and_then(|row| {
                row.ok_or_else(|| StatusMessage::make_not_found_message("Project not found"))
            });
        if result.is_err() {
            // Remove only the empty directory created by this request.
            let _ = std::fs::remove_dir(files.directory(id));
        }
        result
    }

    /// Updates metadata without overwriting file paths written by a concurrent upload.
    pub fn update(app: web::Data<AppData>, entity: Solution) -> Result<Solution, StatusMessage> {
        SolutionDao::update_active(connection(&app)?, &entity)
            .map_err(|error| query_error("Cannot update solution", error))?
            .ok_or_else(|| StatusMessage::make_not_found_message("Solution or project not found"))
    }

    /// Marks a solution removed while retaining its files on disk.
    pub fn delete(app: web::Data<AppData>, id: Uuid) -> Result<Solution, StatusMessage> {
        SolutionDao::delete_active(connection(&app)?, id)
            .map_err(|error| query_error("Cannot delete solution", error))?
            .ok_or_else(solution_not_found)
    }

    /// Returns an active solution, or a not-found response for absent and removed records.
    pub fn find(app: web::Data<AppData>, id: Uuid) -> Result<Solution, StatusMessage> {
        SolutionDao::find_active(connection(&app)?, id)
            .map_err(|error| query_error("Cannot find solution", error))?
            .ok_or_else(solution_not_found)
    }

    /// Saves the input, runs TetrIC, and returns the validated output layout.
    ///
    /// A failed run keeps the input available for inspection and clears its previous output.
    pub fn upload_source(
        app_data: web::Data<AppData>,
        id: Uuid,
        bytes: &[u8],
    ) -> Result<Layout, StatusMessage> {
        let layout = SolutionFiles::parse_source(bytes)?;
        // Keep uploads for the same solution from publishing an older result last.
        let lock = upload_lock(id);
        let _guard = lock.lock().unwrap_or_else(|poisoned| poisoned.into_inner());
        Self::find(app_data.clone(), id)?;
        let files = SolutionFiles::default();
        files.save_source(id, &layout)?;
        SolutionDao::set_source_path(
            connection(&app_data)?,
            id,
            &files.source(id).to_string_lossy(),
        )
        .map_err(|error| {
            eprintln!("{error}");
            StatusMessage::make_internal_server_error_message("Cannot update solution source")
        })?;
        let output = files.process(id)?;
        let publish = connection(&app_data).and_then(|conn| {
            SolutionDao::set_output_path(conn, id, &files.result(id).to_string_lossy())
                .map_err(|error| query_error("Cannot update solution output", error))
        });
        if let Err(error) = publish {
            let _ = std::fs::remove_file(files.result(id));
            return Err(error);
        }
        Ok(output)
    }

    /// Reads the input or output for a solution that is still active.
    pub fn read_layout(
        app_data: web::Data<AppData>,
        id: Uuid,
        output: bool,
    ) -> Result<Layout, StatusMessage> {
        Self::find(app_data, id)?;
        SolutionFiles::default().read(id, output)
    }
}

fn solution_not_found() -> StatusMessage {
    StatusMessage::make_not_found_message("Solution not found")
}
