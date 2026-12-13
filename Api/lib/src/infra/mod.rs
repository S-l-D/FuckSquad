#[cfg(target_arch = "wasm32")]
pub mod store;

#[cfg(not(target_arch = "wasm32"))]
#[path = "store_native.rs"]
pub mod store;
