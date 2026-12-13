//! Route registration and shared request validation.

use actix_web::web;
use common::model::status_message::StatusMessage;
use uuid::Uuid;

mod info_service;
mod project_service;
mod solution_service;

/// Registers the HTTP API and validates UUIDs before executing handlers.
pub fn app_config(config: &mut web::ServiceConfig) {
    config.app_data(web::PathConfig::default().error_handler(|_, _| {
        StatusMessage::make_bad_request_message("Invalid ID in request path").into()
    }));
    info_service::init_routes(config);
    project_service::init_routes(config);
    solution_service::init_routes(config);
}

fn require_id(id: Option<Uuid>) -> Result<(), StatusMessage> {
    if id.is_none() {
        return Err(StatusMessage::make_bad_request_message(
            "An ID is required for updates",
        ));
    }
    Ok(())
}

fn block_error(error: actix_web::error::BlockingError) -> StatusMessage {
    log::error!("Blocking API operation failed: {error}");
    StatusMessage::make_internal_server_error_message("Could not complete the request")
}
