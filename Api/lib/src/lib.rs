//! Shared layout models and optional browser and native HTTP clients.
//! Enable `wasm` for the browser or `native` for desktop; DTOs need neither.

pub mod dto;

#[cfg(any(
    all(feature = "wasm", target_arch = "wasm32"),
    all(feature = "native", not(target_arch = "wasm32"))
))]
mod infra;

#[cfg(any(
    all(feature = "wasm", target_arch = "wasm32"),
    all(feature = "native", not(target_arch = "wasm32"))
))]
pub mod store;
