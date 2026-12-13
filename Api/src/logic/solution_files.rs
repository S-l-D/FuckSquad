//! Validates, stores, and processes one input and output per solution.

use common::model::status_message::StatusMessage;
use std::fs;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::thread;
use std::time::{Duration, Instant};
use tetrislib::dto::model::Layout;
use uuid::Uuid;

/// Each solution owns exactly one source and at most one processed result.
pub struct SolutionFiles {
    root: PathBuf,
}

impl Default for SolutionFiles {
    fn default() -> Self {
        Self {
            root: PathBuf::from("/data"),
        }
    }
}

impl SolutionFiles {
    /// Returns the data directory for a solution ID.
    pub fn directory(&self, id: Uuid) -> PathBuf {
        self.root.join(id.to_string())
    }

    /// Returns the canonical input path.
    pub fn source(&self, id: Uuid) -> PathBuf {
        self.directory(id).join("source.json")
    }

    /// Returns the canonical output path.
    pub fn result(&self, id: Uuid) -> PathBuf {
        self.directory(id).join("result.json")
    }

    /// Creates a new solution directory and refuses to reuse an existing one.
    pub fn create(&self, id: Uuid) -> Result<(), StatusMessage> {
        fs::create_dir_all(&self.root).map_err(storage_error)?;
        // Never reuse another solution's directory during creation.
        fs::create_dir(self.directory(id)).map_err(storage_error)
    }

    /// Deserializes uploaded JSON to the shared layout model.
    pub fn parse_source(bytes: &[u8]) -> Result<Layout, StatusMessage> {
        serde_json::from_slice(bytes).map_err(|error| {
            StatusMessage::make_bad_request_message(&format!("File is not a Layout: {error}"))
        })
    }

    /// Replaces the input and invalidates the previously generated output.
    pub fn save_source(&self, id: Uuid, layout: &Layout) -> Result<(), StatusMessage> {
        // Legacy solutions may have been created before directory provisioning.
        fs::create_dir_all(self.directory(id)).map_err(storage_error)?;
        let bytes = serde_json::to_vec_pretty(layout).map_err(|error| {
            eprintln!("Cannot serialize solution layout: {error}");
            StatusMessage::make_internal_server_error_message("Cannot serialize layout")
        })?;
        let temporary = self
            .directory(id)
            .join(format!(".source-{}.tmp", Uuid::new_v4()));
        let write = (|| {
            fs::write(&temporary, bytes)?;
            // A result computed from the old input is no longer valid.
            match fs::remove_file(self.result(id)) {
                Ok(()) => {}
                Err(error) if error.kind() == std::io::ErrorKind::NotFound => {}
                Err(error) => return Err(error),
            }
            fs::rename(&temporary, self.source(id))
        })();
        if write.is_err() {
            let _ = fs::remove_file(temporary);
        }
        write.map_err(storage_error)
    }

    /// Runs TetrIC with a ten-minute deadline and publishes a valid output.
    pub fn process(&self, id: Uuid) -> Result<Layout, StatusMessage> {
        let binary = std::env::var_os("TETRIC_BIN")
            .map(PathBuf::from)
            .unwrap_or_else(|| PathBuf::from("/usr/local/bin/TetrIC"));
        self.process_with_binary(id, &binary)
    }

    fn process_with_binary(&self, id: Uuid, binary: &Path) -> Result<Layout, StatusMessage> {
        let source = self.source(id);
        let output = source.with_file_name("source_output.json");
        let errors = source.with_file_name("source_errors.json");
        // A failed run must never return a report left by an earlier upload.
        for path in [&output, &errors] {
            match fs::remove_file(path) {
                Ok(()) => {}
                Err(error) if error.kind() == std::io::ErrorKind::NotFound => {}
                Err(error) => return Err(storage_error(error)),
            }
        }
        let result = (|| {
            let mut child = Command::new(binary).arg(&source).spawn().map_err(|error| {
                eprintln!("Cannot start TetrIC: {error}");
                StatusMessage::make_internal_server_error_message(
                    "Input saved, but TetrIC could not start",
                )
            })?;
            let started = Instant::now();
            let status = loop {
                match child.try_wait() {
                    Ok(Some(status)) => break status,
                    Ok(None) if started.elapsed() < Duration::from_secs(600) => {
                        thread::sleep(Duration::from_millis(100));
                    }
                    Ok(None) => {
                        let _ = child.kill();
                        let _ = child.wait();
                        return Err(StatusMessage::make_internal_server_error_message(
                            "Input saved, but TetrIC timed out",
                        ));
                    }
                    Err(error) => {
                        let _ = child.kill();
                        let _ = child.wait();
                        eprintln!("Cannot wait for TetrIC: {error}");
                        return Err(StatusMessage::make_internal_server_error_message(
                            "Input saved, but TetrIC failed",
                        ));
                    }
                }
            };
            if !status.success() {
                eprintln!("TetrIC exited with {status} for solution {id}");
                return Err(match fs::read_to_string(&errors) {
                    // TetrIC uses EX_DATAERR for input validation and incomplete placement.
                    Ok(report) if status.code() == Some(65) => {
                        StatusMessage::make_bad_request_message(&report)
                    }
                    Ok(report) => StatusMessage::make_internal_server_error_message(&report),
                    Err(error) => {
                        eprintln!("Cannot read TetrIC error report for solution {id}: {error}");
                        StatusMessage::make_internal_server_error_message(
                            "Input saved, but TetrIC failed without a readable error report",
                        )
                    }
                });
            }
            // Validate the processor output before making it visible to the API and GUI.
            let bytes = fs::read(&output).map_err(storage_error)?;
            let layout = serde_json::from_slice::<Layout>(&bytes).map_err(|error| {
                eprintln!("TetrIC produced invalid Layout for solution {id}: {error}");
                StatusMessage::make_internal_server_error_message(
                    "TetrIC produced an invalid layout",
                )
            })?;
            fs::rename(&output, self.result(id)).map_err(storage_error)?;
            Ok(layout)
        })();
        if result.is_err() {
            let _ = fs::remove_file(output);
        }
        let _ = fs::remove_file(errors);
        result
    }

    /// Reads an input or output layout, returning not found when it is absent.
    pub fn read(&self, id: Uuid, output: bool) -> Result<Layout, StatusMessage> {
        let path = if output {
            self.result(id)
        } else {
            self.source(id)
        };
        Self::read_layout(&path)
    }

    fn read_layout(path: &Path) -> Result<Layout, StatusMessage> {
        let bytes = fs::read(path).map_err(|error| {
            if error.kind() == std::io::ErrorKind::NotFound {
                StatusMessage::make_not_found_message("Solution layout is not available yet")
            } else {
                storage_error(error)
            }
        })?;
        serde_json::from_slice(&bytes).map_err(|error| {
            eprintln!("Invalid stored layout at {}: {error}", path.display());
            StatusMessage::make_internal_server_error_message("Stored file is not a valid Layout")
        })
    }
}

fn storage_error(error: std::io::Error) -> StatusMessage {
    eprintln!("Solution storage error: {error}");
    StatusMessage::make_internal_server_error_message("Cannot access solution storage")
}

#[cfg(test)]
mod tests {
    use super::*;
    use actix_web::{ResponseError, http::StatusCode};

    #[test]
    fn validates_and_stores_one_typed_source_and_optional_result() {
        let root = std::env::temp_dir().join(format!("tetris-files-{}", Uuid::new_v4()));
        let files = SolutionFiles { root: root.clone() };
        let id = Uuid::new_v4();
        files.create(id).unwrap();
        assert!(files.directory(id).is_dir());
        assert!(files.create(id).is_err());
        assert_eq!(
            files.read(id, false).unwrap_err().status_code(),
            StatusCode::NOT_FOUND
        );
        assert_eq!(
            files.read(id, true).unwrap_err().status_code(),
            StatusCode::NOT_FOUND
        );
        for bytes in [b"not json".as_slice(), b"{}", b"[]", br#"{"design": {}}"#] {
            assert_eq!(
                SolutionFiles::parse_source(bytes)
                    .unwrap_err()
                    .status_code(),
                StatusCode::BAD_REQUEST
            );
        }
        let source = include_bytes!("../../../GUI/examples/layout.json");
        let mut layout = SolutionFiles::parse_source(source).unwrap();
        layout.cells[0].placed = Some(true);
        files.save_source(id, &layout).unwrap();
        assert_eq!(files.read(id, false).unwrap(), layout);
        fs::write(files.result(id), serde_json::to_vec(&layout).unwrap()).unwrap();
        assert_eq!(files.read(id, true).unwrap(), layout);
        // Invalid uploads are rejected before touching either existing file.
        assert!(SolutionFiles::parse_source(b"{}").is_err());
        assert!(files.result(id).exists());
        let mut replacement = layout.clone();
        replacement.cells.clear();
        files.save_source(id, &replacement).unwrap();
        assert_eq!(files.read(id, false).unwrap(), replacement);
        assert!(!files.result(id).exists());
        assert_eq!(fs::read_dir(files.directory(id)).unwrap().count(), 1);
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    #[cfg(all(target_os = "linux", target_arch = "x86_64"))]
    fn runs_tetric_and_publishes_a_readable_result() {
        let binary = Path::new(env!("CARGO_MANIFEST_DIR"))
            .parent()
            .unwrap()
            .join("Release/TetrIC");
        let root = std::env::temp_dir().join(format!("tetris-process-{}", Uuid::new_v4()));
        let files = SolutionFiles { root: root.clone() };
        let id = Uuid::new_v4();
        files.create(id).unwrap();
        let mut input =
            SolutionFiles::parse_source(include_bytes!("../../../GUI/examples/layout.json"))
                .unwrap();
        input.cells[0].x = None;
        input.cells[0].y = None;
        let unplaced_id = input.cells[0].id.clone();
        files.save_source(id, &input).unwrap();
        let output = files.process_with_binary(id, &binary).unwrap();
        assert_eq!(files.read(id, true).unwrap(), output);
        assert!(
            output
                .cells
                .iter()
                .find(|cell| cell.id == unplaced_id)
                .unwrap()
                .is_placed()
        );
        assert_eq!(fs::read_dir(files.directory(id)).unwrap().count(), 2);
        let mut rejected = input;
        rejected.cells.clear();
        files.save_source(id, &rejected).unwrap();
        let error = files.process_with_binary(id, &binary).unwrap_err();
        assert_eq!(error.status_code(), StatusCode::BAD_REQUEST);
        let report: serde_json::Value = serde_json::from_str(&error.message).unwrap();
        assert!(report["summary"]["errors"].as_u64().unwrap() > 0);
        assert!(!files.result(id).exists());
        assert_eq!(fs::read_dir(files.directory(id)).unwrap().count(), 1);
        fs::remove_dir_all(root).unwrap();
    }
}
