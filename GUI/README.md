# Chip Layout Viewer

The viewer browses projects and solutions from the Tetris API. Upload layout JSON
when adding a solution or replacing its input. Select **Output** to view the
processed layout, or read the TetrIC diagnostics in the upload dialog if processing
fails. `examples/layout.json` is a sample input.

## Run the viewer

From `GUI`, use the Dioxus 0.7 CLI:

```sh
rustup target add wasm32-unknown-unknown
dx serve --web
```

For Linux desktop, with the Dioxus desktop system libraries installed:

```sh
cargo run --no-default-features --features desktop
```

Both builds use the deployed Tetris API by default. To use a development API, set
`TETRIS_API_URL` to its base URL when compiling, for example
`TETRIS_API_URL=http://127.0.0.1:30303 dx serve --web`.

## Generate Rust documentation

From `GUI`:

```sh
cargo doc --no-deps --document-private-items --target wasm32-unknown-unknown
cargo doc --no-deps --document-private-items --no-default-features --features desktop
```

From `Api`:

```sh
CONSUMER_TARGET_DIR="$PWD" cargo doc --locked --no-deps --document-private-items
cargo doc --manifest-path lib/Cargo.toml --no-deps --features native
```
