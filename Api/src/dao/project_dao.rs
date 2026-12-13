//! Project queries, including the transactional soft delete of child solutions.

use crate::entity::project::{Project, ProjectHistory};
use crate::entity::solution::Solution;
use common::dao::Connection;
use common::dao::{DaoTrait, Validate};
use common::entity::{EntityTrait, FromRow};
use common::enums::r_status::RStatus;
use uuid::Uuid;

/// PostgreSQL operations for project records.
pub struct ProjectDao {}

impl ProjectDao {
    /// Marks an active project and its solutions removed in a single transaction.
    pub fn delete_with_solutions(
        mut conn: Connection,
        id: Uuid,
    ) -> Result<Option<Project>, postgres::Error> {
        let mut transaction = conn.transaction()?;
        let now = chrono::Utc::now().naive_utc();
        let user = Uuid::nil();
        let Some(row) = transaction.query_opt(
            &format!("UPDATE {} SET rstatus = $1, updt = $2, updu = $3, ver = ver + 1 WHERE uuid = $4 AND rstatus = $5 RETURNING *", Project::get_table_name()),
            &[&RStatus::Removed, &now, &user, &id, &RStatus::Active],
        )? else {
            return Ok(None);
        };
        transaction.execute(
            &format!("UPDATE {} SET rstatus = $1, updt = $2, updu = $3, ver = ver + 1 WHERE project = $4 AND rstatus != $1", Solution::get_table_name()),
            &[&RStatus::Removed, &now, &user, &id],
        )?;
        transaction.commit()?;
        Ok(Some(Project::from_row(row)))
    }

    /// Looks up an active project, distinguishing a missing row from a query failure.
    pub fn find_active(mut conn: Connection, id: Uuid) -> Result<Option<Project>, postgres::Error> {
        let query = format!(
            "SELECT * FROM {} WHERE uuid = $1 AND rstatus = $2",
            Project::get_table_name()
        );
        conn.query_opt(&query, &[&id, &RStatus::Active])
            .map(|row| row.map(Project::from_row))
    }

    /// Updates editable metadata on an active project.
    pub fn update_active(
        mut conn: Connection,
        project: &Project,
    ) -> Result<Option<Project>, postgres::Error> {
        let query = format!(
            "UPDATE {} SET name = $1, description = $2, updu = $3, updt = $4, ver = ver + 1 WHERE uuid = $5 AND rstatus = $6 RETURNING *",
            Project::get_table_name()
        );
        conn.query_opt(
            &query,
            &[
                &project.name,
                &project.description,
                &Uuid::nil(),
                &chrono::Utc::now().naive_utc(),
                &project.uuid,
                &RStatus::Active,
            ],
        )
        .map(|row| row.map(Project::from_row))
    }

    /// Lists active projects in the order shown in the viewer.
    pub fn all(conn: &mut Connection) -> Result<Vec<Project>, postgres::Error> {
        let query = format!(
            "SELECT * FROM {} WHERE rstatus = $1 ORDER BY name, uuid",
            Project::get_table_name()
        );
        conn.query(&query, &[&RStatus::Active])
            .map(Project::from_vec_row)
    }
}

impl DaoTrait<Project> for ProjectDao {}
impl Validate<Project, ProjectHistory> for ProjectDao {}
