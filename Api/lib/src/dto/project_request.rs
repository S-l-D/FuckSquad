//! Editable project metadata for creation or update.

use serde::{Deserialize, Serialize};
use uuid::Uuid;
/// Editable project metadata for creation or update.
#[derive(Serialize, Deserialize, Debug, Clone)]
#[serde(rename_all = "camelCase")]
pub struct ProjectRequest {
    /// An existing ID is required for updates. Creating without one generates a new ID.
    pub id: Option<Uuid>,
    pub name: String,
    pub description: String,
}
