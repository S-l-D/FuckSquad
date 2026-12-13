//! Application operations for projects.

use crate::dao::project_dao::ProjectDao;
use crate::dao::solution_dao::SolutionDao;
use crate::dao::{connection, query_error};
use crate::entity::project::Project;
use crate::entity::solution::Solution;
use actix_web::web;
use common::config::app_data::AppData;
use common::dao::DaoTrait;
use common::model::status_message::StatusMessage;
use std::collections::HashMap;
use tetrislib::dto::project_response::ProjectResponse;
use tetrislib::dto::solution_response::SolutionResponse;
use uuid::Uuid;

/// Operations on project records and their solution tree.
pub struct ProjectLogic;

impl ProjectLogic {
    /// Creates a project with an empty solution tree.
    pub fn create(app: web::Data<AppData>, entity: Project) -> Result<Project, StatusMessage> {
        ProjectDao::create(connection(&app)?, entity, Uuid::nil())
            .map_err(|error| query_error("Cannot create project", error))
    }

    /// Updates metadata for an active project.
    pub fn update(app: web::Data<AppData>, entity: Project) -> Result<Project, StatusMessage> {
        ProjectDao::update_active(connection(&app)?, &entity)
            .map_err(|error| query_error("Cannot update project", error))?
            .ok_or_else(project_not_found)
    }

    /// Removes the project and its solutions from the active tree.
    pub fn delete(app: web::Data<AppData>, id: Uuid) -> Result<Project, StatusMessage> {
        ProjectDao::delete_with_solutions(connection(&app)?, id)
            .map_err(|error| query_error("Cannot delete project", error))?
            .ok_or_else(project_not_found)
    }

    /// Returns metadata for one active project.
    pub fn find(app: web::Data<AppData>, id: Uuid) -> Result<Project, StatusMessage> {
        ProjectDao::find_active(connection(&app)?, id)
            .map_err(|error| query_error("Cannot find project", error))?
            .ok_or_else(project_not_found)
    }

    /// Lists active projects with their solutions, using one query per record type.
    pub fn all(app: web::Data<AppData>) -> Result<Vec<ProjectResponse>, StatusMessage> {
        let mut conn = connection(&app)?;
        let projects = ProjectDao::all(&mut conn)
            .map_err(|error| query_error("Cannot list projects", error))?;
        if projects.is_empty() {
            return Ok(Vec::new());
        }
        let ids: Vec<_> = projects.iter().map(|project| project.uuid).collect();
        let solutions = SolutionDao::for_projects(&mut conn, &ids)
            .map_err(|error| query_error("Cannot list solutions", error))?;
        drop(conn);
        Ok(Self::with_solutions(projects, solutions))
    }

    fn with_solutions(projects: Vec<Project>, solutions: Vec<Solution>) -> Vec<ProjectResponse> {
        let mut by_project: HashMap<Uuid, Vec<SolutionResponse>> = HashMap::new();
        for solution in solutions {
            by_project
                .entry(solution.project)
                .or_default()
                .push(solution.to_response());
        }
        projects
            .into_iter()
            .map(|project| {
                let mut response = project.to_response();
                response.solutions = by_project.remove(&project.uuid).unwrap_or_default();
                response
            })
            .collect()
    }
}

fn project_not_found() -> StatusMessage {
    StatusMessage::make_not_found_message("Project not found")
}
