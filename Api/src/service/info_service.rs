//! Lightweight API availability endpoint.

use actix_web::{HttpResponse, get, web};
use common::model::status_message::StatusMessage;

/// Registers the `/info` availability endpoint.
pub fn init_routes(config: &mut web::ServiceConfig) {
    config.service(web::scope("info").service(uptime));
}

/// Responds when the API is serving requests. The body is a legacy JSON string.
#[get("uptime")]
pub async fn uptime() -> Result<HttpResponse, StatusMessage> {
    Ok(HttpResponse::Ok().json("Uptime"))
}
