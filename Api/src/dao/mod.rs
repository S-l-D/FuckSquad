//! PostgreSQL queries and connection handling.

use common::config::app_data::AppData;
use common::dao::{Connection, Validate};
use common::model::status_message::StatusMessage;

pub mod project_dao;
pub mod solution_dao;

/// Checks that PostgreSQL has the tables expected by the project and solution entities.
pub fn validate_all(conn: &mut Connection) {
    project_dao::ProjectDao::validate(conn);
    solution_dao::SolutionDao::validate(conn);
}

/// Gets a connection without panicking when the pool is unavailable or exhausted.
pub fn connection(app: &AppData) -> Result<Connection, StatusMessage> {
    let unavailable =
        || StatusMessage::make_internal_server_error_message("Database is unavailable");
    let pool = app.pool.as_ref().ok_or_else(unavailable)?;
    pool.get().map_err(|error| {
        log::error!("Cannot acquire a database connection: {error}");
        unavailable()
    })
}

/// Logs database errors without exposing query details in the response.
pub fn query_error(operation: &str, error: postgres::Error) -> StatusMessage {
    log::error!("{operation}: {error}");
    StatusMessage::make_internal_server_error_message(operation)
}

#[cfg(test)]
mod tests {
    use super::{project_dao::ProjectDao, solution_dao::SolutionDao};
    use crate::entity::{project::Project, solution::Solution};
    use common::dao::DaoTrait;
    use postgres::NoTls;
    use r2d2_postgres::PostgresConnectionManager;
    use uuid::Uuid;

    #[test]
    #[ignore = "requires PostgreSQL with the API schema and TETRIS_AUDIT_DATABASE_URL"]
    fn metadata_keeps_layout_paths_and_respects_project_soft_delete() {
        let url = std::env::var("TETRIS_AUDIT_DATABASE_URL").unwrap();
        let manager = PostgresConnectionManager::new(url.parse().unwrap(), NoTls);
        let pool = r2d2::Pool::builder().max_size(1).build(manager).unwrap();
        // The session-local tables shadow the regular tables for the duration of this test.
        pool.get()
            .unwrap()
            .batch_execute(
                "CREATE TEMP TABLE project (LIKE public.project INCLUDING ALL);
             CREATE TEMP TABLE solution (LIKE public.solution INCLUDING ALL);
             ALTER TABLE solution ADD FOREIGN KEY (project) REFERENCES project (uuid);",
            )
            .unwrap();

        let project_id = Uuid::new_v4();
        let mut project = Project {
            uuid: project_id,
            name: "Audit project".into(),
            ..Default::default()
        };
        ProjectDao::create(pool.get().unwrap(), project.clone(), Uuid::nil()).unwrap();
        project.name = "Renamed project".into();
        assert_eq!(
            ProjectDao::update_active(pool.get().unwrap(), &project)
                .unwrap()
                .unwrap()
                .name,
            project.name
        );

        let mut solution = Solution {
            uuid: Uuid::new_v4(),
            project: project_id,
            name: "Test placement".into(),
            version: "1".into(),
            ..Default::default()
        };
        SolutionDao::create_active(pool.get().unwrap(), &solution)
            .unwrap()
            .unwrap();
        SolutionDao::set_source_path(pool.get().unwrap(), solution.uuid, "source.json").unwrap();
        SolutionDao::set_output_path(pool.get().unwrap(), solution.uuid, "result.json").unwrap();
        solution.name = "Renamed solution".into();
        let updated = SolutionDao::update_active(pool.get().unwrap(), &solution)
            .unwrap()
            .unwrap();
        assert_eq!(updated.name, solution.name);
        assert_eq!(updated.input_path, "source.json");
        assert_eq!(updated.output_path.as_deref(), Some("result.json"));

        ProjectDao::delete_with_solutions(pool.get().unwrap(), project_id)
            .unwrap()
            .unwrap();
        assert!(
            ProjectDao::find_active(pool.get().unwrap(), project_id)
                .unwrap()
                .is_none()
        );
        assert!(
            SolutionDao::find_active(pool.get().unwrap(), solution.uuid)
                .unwrap()
                .is_none()
        );
        assert!(
            ProjectDao::update_active(pool.get().unwrap(), &project)
                .unwrap()
                .is_none()
        );
        assert!(
            SolutionDao::update_active(pool.get().unwrap(), &solution)
                .unwrap()
                .is_none()
        );
        solution.uuid = Uuid::new_v4();
        assert!(
            SolutionDao::create_active(pool.get().unwrap(), &solution)
                .unwrap()
                .is_none()
        );
    }
}
