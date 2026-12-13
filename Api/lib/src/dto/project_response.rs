//! Project metadata returned by the API.

use crate::dto::solution_response::SolutionResponse;
use serde::{Deserialize, Serialize};
use uuid::Uuid;

/// Project metadata returned by the API.
#[derive(Serialize, Deserialize, Debug, Clone)]
#[serde(rename_all = "camelCase")]
pub struct ProjectResponse {
    pub id: Uuid,
    pub name: String,
    pub description: String,
    /// Populated by `GET /project/all`. Other project responses leave it empty.
    #[serde(default)]
    pub solutions: Vec<SolutionResponse>,
}
