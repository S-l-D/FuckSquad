//! HTTP routes for project metadata and the project tree.

use crate::entity::project::Project;
use crate::logic::project_logic::ProjectLogic;
use crate::service::{block_error, require_id};
use actix_web::{HttpResponse, delete, get, post, put, web};
use common::config::app_data::AppData;
use common::model::status_message::StatusMessage;
use tetrislib::dto::project_request::ProjectRequest;
use uuid::Uuid;

/// Registers the `/project` routes. The static `/all` route precedes the ID route.
pub fn init_routes(config: &mut web::ServiceConfig) {
    config.service(
        web::scope("/project")
            .service(create)
            .service(update)
            .service(delete)
            .service(all)
            .service(get),
    );
}

/// Creates a project and returns its metadata.
#[post("")]
pub async fn create(
    app: web::Data<AppData>,
    request: web::Json<ProjectRequest>,
) -> Result<HttpResponse, StatusMessage> {
    let project = web::block(move || ProjectLogic::create(app, Project::from_request(&request)))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(project.to_response()))
}

/// Updates a project by the ID supplied in the JSON body.
#[put("")]
pub async fn update(
    app: web::Data<AppData>,
    request: web::Json<ProjectRequest>,
) -> Result<HttpResponse, StatusMessage> {
    require_id(request.id)?;
    let project = web::block(move || ProjectLogic::update(app, Project::from_request(&request)))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(project.to_response()))
}

/// Soft deletes a project and its solutions.
#[delete("/{id}")]
pub async fn delete(
    app: web::Data<AppData>,
    id: web::Path<Uuid>,
) -> Result<HttpResponse, StatusMessage> {
    let project = web::block(move || ProjectLogic::delete(app, id.into_inner()))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(project.to_response()))
}

/// Returns every active project with its related solutions.
#[get("/all")]
pub async fn all(app: web::Data<AppData>) -> Result<HttpResponse, StatusMessage> {
    let projects = web::block(move || ProjectLogic::all(app))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(projects))
}

/// Returns one project with an empty `solutions` list.
#[get("/{id}")]
pub async fn get(
    app: web::Data<AppData>,
    id: web::Path<Uuid>,
) -> Result<HttpResponse, StatusMessage> {
    let project = web::block(move || ProjectLogic::find(app, id.into_inner()))
        .await
        .map_err(block_error)??;
    Ok(HttpResponse::Ok().json(project.to_response()))
}
