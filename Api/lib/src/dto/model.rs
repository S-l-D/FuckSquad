//! The layout JSON exchanged with the processor and viewer.

use serde::{Deserialize, Serialize};

/// A chip layout accepted by the API or returned by TetrIC.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Layout {
    pub design: Design,
    #[serde(default)]
    pub rows: Vec<Row>,
    #[serde(default)]
    pub blockages: Vec<Blockage>,
    #[serde(default)]
    pub cells: Vec<Cell>,
    #[serde(default)]
    pub nets: Vec<Net>,
    #[serde(default)]
    pub pad_locations: Vec<PadLocation>,
    #[serde(default)]
    pub tetris_params: Option<TetrisParams>,
}

/// Chip dimensions, boundaries, and placement grid.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Design {
    pub chip_width: f64,
    pub chip_height: f64,
    pub row_height: f64,
    pub row_spacing: f64,
    pub grid_size: f64,
    pub left_boundary: f64,
    pub right_boundary: f64,
    pub top_boundary: f64,
    pub bottom_boundary: f64,
}

/// A standard cell with optional lower-left placement coordinates.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Cell {
    pub id: String,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub x: Option<f64>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub y: Option<f64>,
    /// Explicit placement flag when supplied by the layout format.
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub placed: Option<bool>,
    pub width: f64,
    pub height: f64,
    #[serde(rename = "type")]
    pub cell_type: String,
    pub priority: i32,
}

impl Cell {
    /// Checks the explicit flag and coordinates, or infers placement for legacy layouts.
    pub fn is_placed(&self) -> bool {
        self.placed != Some(false)
            && matches!((self.x, self.y), (Some(x), Some(y)) if x.is_finite() && y.is_finite())
    }
}

/// A horizontal row available to the placement algorithm when enabled.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Row {
    pub id: String,
    pub y: f64,
    pub height: f64,
    pub width: f64,
    pub available: bool,
}

/// A rectangular area reserved from placement.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Blockage {
    pub id: String,
    pub x: f64,
    pub y: f64,
    pub width: f64,
    pub height: f64,
}

/// A connection between cells and pads.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct Net {
    pub net_id: String,
    pub cells: Vec<String>,
    #[serde(default)]
    pub pads: Vec<String>,
    pub weight: f64,
}

/// The location of a pad in layout coordinates.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct PadLocation {
    pub id: String,
    pub x: f64,
    pub y: f64,
}

/// Placement options passed to TetrIC.
#[derive(Clone, Debug, PartialEq, Serialize, Deserialize)]
pub struct TetrisParams {
    pub ordering_strategy: Option<String>,
    pub cost_function: String,
    pub site_width: f64,
    pub rotation_allowed: Option<bool>,
    pub allow_multistory: bool,
    pub gap_penalty: Option<f64>,
    pub boundary_penalty: Option<f64>,
    pub seed: Option<u64>,
}
