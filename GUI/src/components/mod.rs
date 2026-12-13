//! Viewer panels and shared selection state.

pub mod canvas;
pub mod inspector;
pub mod projects;

/// A selected layout object, identified by its kind and ID.
#[derive(Clone, PartialEq)]
pub enum SelectedObject {
    Cell(String),
    Blockage(String),
    Pad(String),
}
