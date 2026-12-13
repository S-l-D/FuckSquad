use reqwest::{Client, RequestBuilder};
use serde::{Serialize, de::DeserializeOwned};

const BASE_URL: &str = "https://tetrisapi.webschool.au";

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
    if !status.is_success() {
        return Err(format!("Request failed (HTTP {}): {body}", status.as_u16()));
    }
    serde_json::from_str(&body).map_err(|error| format!("Invalid response JSON: {error}"))
}

pub async fn get<M: DeserializeOwned>(url: &str) -> Result<M, String> {
    send(Client::new().get(format!("{BASE_URL}/{url}"))).await
}

pub async fn post<T: Serialize, M: DeserializeOwned>(url: &str, body: T) -> Result<M, String> {
    send(Client::new().post(format!("{BASE_URL}/{url}")).json(&body)).await
}

pub async fn put<T: Serialize, M: DeserializeOwned>(url: &str, body: T) -> Result<M, String> {
    send(Client::new().put(format!("{BASE_URL}/{url}")).json(&body)).await
}

pub async fn put_bytes<M: DeserializeOwned>(url: &str, body: Vec<u8>) -> Result<M, String> {
    send(
        Client::new()
            .put(format!("{BASE_URL}/{url}"))
            .header("Content-Type", "application/octet-stream")
            .body(body),
    )
    .await
}

pub async fn delete<M: DeserializeOwned>(url: &str) -> Result<M, String> {
    send(Client::new().delete(format!("{BASE_URL}/{url}"))).await
}
