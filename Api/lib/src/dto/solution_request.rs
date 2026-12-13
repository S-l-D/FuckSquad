//! Editable solution metadata for creation or update.

use serde::{Deserialize, Serialize};
use uuid::Uuid;

/// Editable solution metadata for creation or update.
#[derive(Serialize, Deserialize, Debug, Clone)]
#[serde(rename_all = "camelCase")]
pub struct SolutionRequest {
    /// An existing ID is required for updates. Creating without one generates a new ID.
    pub id: Option<Uuid>,
    pub project: Uuid,
    /// Legacy input path. File storage is managed by the server.
    #[serde(default)]
    pub input_path: String,
    /// Legacy output path. File storage is managed by the server.
    pub output_path: Option<String>,
    pub name: String,
    pub version: String,
}
