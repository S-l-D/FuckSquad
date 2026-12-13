//! Native HTTP transport with connection pooling across requests.

use super::{BASE_URL, decode_response};
use reqwest::{Client, RequestBuilder};
use serde::{Serialize, de::DeserializeOwned};
use std::sync::LazyLock;

static CLIENT: LazyLock<Client> = LazyLock::new(Client::new);

fn endpoint(path: &str) -> String {
    format!("{}/{path}", BASE_URL.trim_end_matches('/'))
}

async fn send<M: DeserializeOwned>(request: RequestBuilder) -> Result<M, String> {
    let response = request
        .send()
        .await
        .map_err(|error| format!("Request failed: {error}"))?;
    let status = response.status();
    let body = response
        .text()
        .await
        .map_err(|error| format!("Cannot read response: {error}"))?;
    decode_response(status.as_u16(), &body)
}

pub async fn get<M: DeserializeOwned>(path: &str) -> Result<M, String> {
    send(CLIENT.get(endpoint(path))).await
}

pub async fn post<T: Serialize, M: DeserializeOwned>(path: &str, body: T) -> Result<M, String> {
    send(CLIENT.post(endpoint(path)).json(&body)).await
}

pub async fn put<T: Serialize, M: DeserializeOwned>(path: &str, body: T) -> Result<M, String> {
    send(CLIENT.put(endpoint(path)).json(&body)).await
}

pub async fn put_bytes<M: DeserializeOwned>(path: &str, body: Vec<u8>) -> Result<M, String> {
    send(
        CLIENT
            .put(endpoint(path))
            .header("Content-Type", "application/octet-stream")
            .body(body),
    )
    .await
}

pub async fn delete<M: DeserializeOwned>(path: &str) -> Result<M, String> {
    send(CLIENT.delete(endpoint(path))).await
}
