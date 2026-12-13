//! HTTP client operations for projects, solutions, and layouts.
//!
//! Set `TETRIS_API_URL` at build time to use a different API origin.

use crate::dto::model::Layout;
use crate::dto::project_request::ProjectRequest;
use crate::dto::project_response::ProjectResponse;
use crate::dto::solution_request::SolutionRequest;
use crate::dto::solution_response::SolutionResponse;
use crate::infra::store::{delete, get, post, put, put_bytes};

/// Returns active projects with their related solutions.
pub async fn all_projects() -> Result<Vec<ProjectResponse>, String> {
    get("project/all").await
}

/// Creates a project and returns its metadata.
pub async fn create_project(request: ProjectRequest) -> Result<ProjectResponse, String> {
    post("project", request).await
}

/// Updates a project identified by the request ID.
pub async fn update_project(request: ProjectRequest) -> Result<ProjectResponse, String> {
    put("project", request).await
}

/// Creates a solution under a project.
pub async fn create_solution(request: SolutionRequest) -> Result<SolutionResponse, String> {
    post("solution", request).await
}

/// Updates solution metadata identified by the request ID.
pub async fn update_solution(request: SolutionRequest) -> Result<SolutionResponse, String> {
    put("solution", request).await
}

/// Soft deletes a project and its related solutions.
pub async fn delete_project(id: &str) -> Result<ProjectResponse, String> {
    delete(&format!("project/{id}")).await
}

/// Soft deletes a solution.
pub async fn delete_solution(id: &str) -> Result<SolutionResponse, String> {
    delete(&format!("solution/{id}")).await
}

/// Uploads layout JSON bytes and returns the processed layout.
///
/// # Errors
///
/// Returns the API error message or transport error. When TetrIC supplies a
/// diagnostic report, the error string contains its JSON.
pub async fn upload_solution_source(id: &str, bytes: Vec<u8>) -> Result<Layout, String> {
    put_bytes(&format!("solution/{id}/source"), bytes).await
}

/// Loads the output layout when `output` is true, or the input otherwise.
pub async fn solution_layout(id: &str, output: bool) -> Result<Layout, String> {
    let file = if output { "result" } else { "source" };
    get(&format!("solution/{id}/{file}")).await
}
