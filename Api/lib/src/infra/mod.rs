//! Transport selection and response decoding shared by the browser and desktop clients.

use serde::{Deserialize, de::DeserializeOwned};

#[cfg(target_arch = "wasm32")]
pub mod store;

#[cfg(not(target_arch = "wasm32"))]
#[path = "store_native.rs"]
pub mod store;

const BASE_URL: &str = match option_env!("TETRIS_API_URL") {
    Some(url) => url,
    None => "https://tetrisapi.webschool.au",
};

#[derive(Deserialize)]
struct StatusMessage {
    message: String,
}

fn decode_response<M: DeserializeOwned>(status: u16, body: &str) -> Result<M, String> {
    if (200..300).contains(&status) {
        return serde_json::from_str(body)
            .map_err(|error| format!("Invalid response JSON: {error}"));
    }
    if let Ok(error) = serde_json::from_str::<StatusMessage>(body)
        && !error.message.trim().is_empty()
    {
        // Processor errors carry a JSON report in this field. Keep it intact for the UI.
        return Err(error.message);
    }
    if body.trim().is_empty() {
        Err(format!("Request failed (HTTP {status})"))
    } else {
        Err(format!("Request failed (HTTP {status}): {body}"))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn error_envelopes_keep_the_processor_report_intact() {
        let report = r#"{"errors":[{"message":"Invalid cell"}]}"#;
        let body = serde_json::json!({"message": report}).to_string();
        assert_eq!(decode_response::<String>(400, &body).unwrap_err(), report);
        assert_eq!(
            decode_response::<String>(502, "Gateway unavailable").unwrap_err(),
            "Request failed (HTTP 502): Gateway unavailable"
        );
        assert_eq!(decode_response::<String>(200, "\"ok\"").unwrap(), "ok");
    }
}
