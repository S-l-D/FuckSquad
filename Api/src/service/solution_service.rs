//! HTTP routes for solution metadata, upload, and layout retrieval.

use crate::entity::solution::Solution;
use crate::logic::solution_logic::SolutionLogic;
use crate::service::{block_error, require_id};
use actix_web::web::Json;
use actix_web::{HttpResponse, delete, get, post, put, web};
use common::config::app_data::AppData;
use common::model::status_message::StatusMessage;
use tetrislib::dto::solution_request::SolutionRequest;
use uuid::Uuid;

/// Registers `/solution` routes and applies the binary upload limit.
pub fn init_routes(config: &mut web::ServiceConfig) {
    config.service(
        web::scope("/solution")
            .app_data(web::PayloadConfig::new(16 * 1024 * 1024))
            .service(create)
            .service(update)
            .service(upload_source)
            .service(source)
            .service(result)
            .service(delete)
            .service(get),
    );
}

/// Creates a solution and its storage directory.
#[post("")]
pub async fn create(
    app: web::Data<AppData>,
    request: Json<SolutionRequest>,
) -> Result<HttpResponse, StatusMessage> {
    let response = web::block(move || {
        SolutionLogic::create(app, Solution::from_request(&request))
            .map(|solution| solution.to_response())
    })
    .await
    .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(response))
}

/// Updates editable solution metadata. The server manages layout files separately.
#[put("")]
pub async fn update(
    app: web::Data<AppData>,
    request: Json<SolutionRequest>,
) -> Result<HttpResponse, StatusMessage> {
    require_id(request.id)?;
    let response = web::block(move || {
        SolutionLogic::update(app, Solution::from_request(&request))
            .map(|solution| solution.to_response())
    })
    .await
    .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(response))
}

/// Soft deletes a solution.
#[delete("/{id}")]
pub async fn delete(
    app: web::Data<AppData>,
    id: web::Path<Uuid>,
) -> Result<HttpResponse, StatusMessage> {
    let response = web::block(move || {
        SolutionLogic::delete(app, id.into_inner()).map(|solution| solution.to_response())
    })
    .await
    .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(response))
}

/// Returns solution metadata and the current layout availability.
#[get("/{id}")]
pub async fn get(
    app: web::Data<AppData>,
    id: web::Path<Uuid>,
) -> Result<HttpResponse, StatusMessage> {
    let response = web::block(move || {
        SolutionLogic::find(app, id.into_inner()).map(|solution| solution.to_response())
    })
    .await
    .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(response))
}

/// Accepts layout JSON as bytes and returns the processed layout.
///
/// TetrIC validation failures return HTTP 400 with a diagnostic report in `StatusMessage.message`.
#[put("/{id}/source")]
pub async fn upload_source(
    app_data: web::Data<AppData>,
    id: web::Path<Uuid>,
    body: web::Bytes,
) -> Result<HttpResponse, StatusMessage> {
    let layout = web::block(move || SolutionLogic::upload_source(app_data, id.into_inner(), &body))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(layout))
}

/// Returns the saved input layout if an upload has reached storage.
#[get("/{id}/source")]
pub async fn source(
    app_data: web::Data<AppData>,
    id: web::Path<Uuid>,
) -> Result<HttpResponse, StatusMessage> {
    let layout = web::block(move || SolutionLogic::read_layout(app_data, id.into_inner(), false))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(layout))
}

/// Returns the processed output layout, or HTTP 404 if unavailable.
#[get("/{id}/result")]
pub async fn result(
    app_data: web::Data<AppData>,
    id: web::Path<Uuid>,
) -> Result<HttpResponse, StatusMessage> {
    let layout = web::block(move || SolutionLogic::read_layout(app_data, id.into_inner(), true))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(layout))
}

#[cfg(test)]
mod tests {
    use super::*;
    use actix_web::{App, http::StatusCode, test};
    use common::config::{Config, DatabaseConfig, ServerConfig, ServicesConfig};

    fn app_data() -> web::Data<AppData> {
        let config = Config {
            server: ServerConfig {
                host: "127.0.0.1".into(),
                port: 0,
                root: None,
            },
            database: DatabaseConfig { url: String::new() },
            services: ServicesConfig {
                schema: String::new(),
                socket: None,
                env: None,
                suffix: None,
            },
        };
        web::Data::new(AppData::new_with_public_bytes(
            None,
            config,
            "test".into(),
            "test".into(),
            vec![0],
        ))
    }

    #[actix_web::test]
    async fn invalid_octet_stream_is_http_400_before_database_access() {
        let app = test::init_service(App::new().app_data(app_data()).configure(init_routes)).await;
        let url = format!("/solution/{}/source", Uuid::new_v4());
        for body in ["not json", "{}", r#"{"design": {}}"#] {
            let request = test::TestRequest::put()
                .uri(&url)
                .insert_header(("Content-Type", "application/octet-stream"))
                .set_payload(body)
                .to_request();
            let response = test::call_service(&app, request).await;
            assert_eq!(response.status(), StatusCode::BAD_REQUEST);
            let error: StatusMessage = test::read_body_json(response).await;
            assert!(error.message.contains("not a Layout"));
        }
        let request = test::TestRequest::put()
            .uri(&url)
            .insert_header(("Content-Type", "application/octet-stream"))
            .set_payload(vec![b' '; 16 * 1024 * 1024 + 1])
            .to_request();
        assert_eq!(
            test::call_service(&app, request).await.status(),
            StatusCode::PAYLOAD_TOO_LARGE
        );
    }

    #[actix_web::test]
    async fn metadata_routes_reject_missing_and_malformed_ids() {
        let app = test::init_service(
            App::new()
                .app_data(app_data())
                .configure(crate::service::app_config),
        )
        .await;
        for resource in ["project", "solution"] {
            let path = format!("/{resource}/invalid-id");
            for method in [
                actix_web::http::Method::GET,
                actix_web::http::Method::DELETE,
            ] {
                let request = test::TestRequest::default()
                    .method(method)
                    .uri(&path)
                    .to_request();
                assert_eq!(
                    test::call_service(&app, request).await.status(),
                    StatusCode::BAD_REQUEST
                );
            }
        }
        for (resource, body) in [
            (
                "project",
                serde_json::json!({"name": "Project", "description": ""}),
            ),
            (
                "solution",
                serde_json::json!({"name": "Solution", "project": Uuid::nil(), "version": "1"}),
            ),
        ] {
            let request = test::TestRequest::put()
                .uri(&format!("/{resource}"))
                .set_json(body)
                .to_request();
            assert_eq!(
                test::call_service(&app, request).await.status(),
                StatusCode::BAD_REQUEST
            );
        }
    }
}
