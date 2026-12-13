//! PostgreSQL representation of a solution.

use chrono::NaiveDateTime;
use common::entity::{EntityTrait, FromRow, History};
use common::enums::r_status::RStatus;
use serde::{Deserialize, Serialize};
use tetrislib::dto::solution_request::SolutionRequest;
use tetrislib::dto::solution_response::SolutionResponse;
use uuid::Uuid;

/// A solution row with its audit fields.
#[derive(
    Clone, Serialize, Deserialize, Debug, PartialEq, Default, FromRow, EntityTrait, History,
)]
pub struct Solution {
    pub uuid: Uuid,
    pub updu: Uuid,
    pub updt: NaiveDateTime,
    pub ver: i32,
    pub rstatus: RStatus,
    pub project: Uuid,
    pub input_path: String,          // pointer to file with unplaced layout
    pub output_path: Option<String>, // pointer to file with layout
    pub name: String,
    pub version: String,
}

impl Solution {
    /// Maps editable client fields to a database entity.
    pub fn from_request(request: &SolutionRequest) -> Solution {
        Solution {
            uuid: request.id.unwrap_or_else(Uuid::new_v4),
            updu: Default::default(),
            updt: Default::default(),
            ver: 0,
            rstatus: Default::default(),
            project: request.project,
            input_path: String::new(),
            output_path: None,
            name: request.name.clone(),
            version: request.version.clone(),
        }
    }

    /// Builds the metadata returned by the HTTP API.
    pub fn to_response(&self) -> SolutionResponse {
        let files = crate::logic::solution_files::SolutionFiles::default();
        let source = files.source(self.uuid);
        let result = files.result(self.uuid);
        SolutionResponse {
            id: self.uuid,
            project: self.project,
            input_path: if source.is_file() {
                source.to_string_lossy().into_owned()
            } else {
                String::new()
            },
            output_path: result
                .is_file()
                .then(|| result.to_string_lossy().into_owned()),
            name: self.name.clone(),
            version: self.version.clone(),
        }
    }
}
