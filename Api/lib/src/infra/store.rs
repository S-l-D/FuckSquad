//! Browser HTTP transport using the Fetch API.

use super::{BASE_URL, decode_response};
use serde::{Serialize, de::DeserializeOwned};
use wasm_bindgen::{JsCast, JsValue};
use wasm_bindgen_futures::JsFuture;
use web_sys::{Request, RequestInit, RequestMode, Response};

fn options(method: &str) -> RequestInit {
    let options = RequestInit::new();
    options.set_method(method);
    options.set_mode(RequestMode::Cors);
    options
}

async fn send<M: DeserializeOwned>(
    path: &str,
    options: &RequestInit,
    content_type: Option<&str>,
) -> Result<M, String> {
    let url = format!("{}/{path}", BASE_URL.trim_end_matches('/'));
    let request = Request::new_with_str_and_init(&url, options)
        .map_err(|error| format!("Cannot create request: {error:?}"))?;
    if let Some(content_type) = content_type {
        request
            .headers()
            .set("Content-Type", content_type)
            .map_err(|error| format!("Cannot set content type: {error:?}"))?;
    }
    let window = web_sys::window().ok_or("Browser window is unavailable")?;
    let response: Response = JsFuture::from(window.fetch_with_request(&request))
        .await
        .map_err(|error| format!("Request failed: {error:?}"))?
        .dyn_into()
        .map_err(|error| format!("Invalid fetch response: {error:?}"))?;
    let text = response
        .text()
        .map_err(|error| format!("Cannot read response: {error:?}"))?;
    let text = JsFuture::from(text)
        .await
        .map_err(|error| format!("Cannot read response: {error:?}"))?
        .as_string()
        .ok_or("Response body is not text")?;
    decode_response(response.status(), &text)
}

async fn send_json<T: Serialize, M: DeserializeOwned>(
    method: &str,
    path: &str,
    body: T,
) -> Result<M, String> {
    let body = serde_json::to_string(&body)
        .map_err(|error| format!("Cannot encode request JSON: {error}"))?;
    let options = options(method);
    options.set_body(&JsValue::from_str(&body));
    send(path, &options, Some("application/json")).await
}

pub async fn get<M: DeserializeOwned>(path: &str) -> Result<M, String> {
    send(path, &options("GET"), None).await
}

pub async fn post<T: Serialize, M: DeserializeOwned>(path: &str, body: T) -> Result<M, String> {
    send_json("POST", path, body).await
}

pub async fn put<T: Serialize, M: DeserializeOwned>(path: &str, body: T) -> Result<M, String> {
    send_json("PUT", path, body).await
}

pub async fn put_bytes<M: DeserializeOwned>(path: &str, mut body: Vec<u8>) -> Result<M, String> {
    let options = options("PUT");
    options.set_body_opt_u8_slice(Some(&mut body));
    send(path, &options, Some("application/octet-stream")).await
}

pub async fn delete<M: DeserializeOwned>(path: &str) -> Result<M, String> {
    send(path, &options("DELETE"), None).await
}
