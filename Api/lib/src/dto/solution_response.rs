//! Solution metadata and availability of its input and output layouts.

use serde::{Deserialize, Serialize};
use uuid::Uuid;

/// Solution metadata and availability of its input and output layouts.
#[derive(Serialize, Deserialize, Debug, Clone)]
#[serde(rename_all = "camelCase")]
pub struct SolutionResponse {
    pub id: Uuid,
    pub project: Uuid,
    /// Empty until an input layout has been saved.
    pub input_path: String,
    /// Present when the processed output exists.
    pub output_path: Option<String>,
    pub name: String,
    pub version: String,
}
