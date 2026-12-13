//! Solution queries. Metadata edits leave file paths to the upload operation.

use crate::entity::project::Project;
use crate::entity::solution::{Solution, SolutionHistory};
use common::dao::Connection;
use common::dao::{DaoTrait, Validate};
use common::entity::{EntityTrait, FromRow};
use common::enums::r_status::RStatus;
use uuid::Uuid;

/// PostgreSQL operations for solution records.
pub struct SolutionDao {}

impl SolutionDao {
    /// Locks the active parent until upload-independent metadata changes commit.
    /// This serializes creation and moves with the parent's soft delete.
    fn lock_project(
        transaction: &mut postgres::Transaction<'_>,
        id: Uuid,
    ) -> Result<bool, postgres::Error> {
        let query = format!(
            "SELECT uuid FROM {} WHERE uuid = $1 AND rstatus = $2 FOR SHARE",
            Project::get_table_name()
        );
        transaction
            .query_opt(&query, &[&id, &RStatus::Active])
            .map(|row| row.is_some())
    }

    /// Creates a solution if the parent project is still active.
    pub fn create_active(
        mut conn: Connection,
        solution: &Solution,
    ) -> Result<Option<Solution>, postgres::Error> {
        let mut transaction = conn.transaction()?;
        if !Self::lock_project(&mut transaction, solution.project)? {
            return Ok(None);
        }
        let query = format!(
            "INSERT INTO {} (uuid, updu, updt, ver, rstatus, project, input_path, output_path, name, version) VALUES ($1, $2, $3, 0, $4, $5, $6, NULL, $7, $8) RETURNING *",
            Solution::get_table_name()
        );
        let row = transaction.query_one(
            &query,
            &[
                &solution.uuid,
                &Uuid::nil(),
                &chrono::Utc::now().naive_utc(),
                &RStatus::Active,
                &solution.project,
                &solution.input_path,
                &solution.name,
                &solution.version,
            ],
        )?;
        transaction.commit()?;
        Ok(Some(Solution::from_row(row)))
    }

    /// Updates an active solution and verifies that its destination project is active.
    pub fn update_active(
        mut conn: Connection,
        solution: &Solution,
    ) -> Result<Option<Solution>, postgres::Error> {
        let mut transaction = conn.transaction()?;
        if !Self::lock_project(&mut transaction, solution.project)? {
            return Ok(None);
        }
        let query = format!(
            "UPDATE {} SET project = $1, name = $2, version = $3, updu = $4, updt = $5, ver = ver + 1 WHERE uuid = $6 AND rstatus = $7 RETURNING *",
            Solution::get_table_name()
        );
        let row = transaction.query_opt(
            &query,
            &[
                &solution.project,
                &solution.name,
                &solution.version,
                &Uuid::nil(),
                &chrono::Utc::now().naive_utc(),
                &solution.uuid,
                &RStatus::Active,
            ],
        )?;
        transaction.commit()?;
        Ok(row.map(Solution::from_row))
    }

    /// Soft deletes an active solution and leaves its files on disk.
    pub fn delete_active(
        mut conn: Connection,
        id: Uuid,
    ) -> Result<Option<Solution>, postgres::Error> {
        let query = format!(
            "UPDATE {} SET rstatus = $1, updu = $2, updt = $3, ver = ver + 1 WHERE uuid = $4 AND rstatus = $5 RETURNING *",
            Solution::get_table_name()
        );
        conn.query_opt(
            &query,
            &[
                &RStatus::Removed,
                &Uuid::nil(),
                &chrono::Utc::now().naive_utc(),
                &id,
                &RStatus::Active,
            ],
        )
        .map(|row| row.map(Solution::from_row))
    }

    /// Looks up a solution available to the client.
    pub fn find_active(
        mut conn: Connection,
        id: Uuid,
    ) -> Result<Option<Solution>, postgres::Error> {
        let query = format!(
            "SELECT * FROM {} WHERE uuid = $1 AND rstatus = $2",
            Solution::get_table_name()
        );
        conn.query_opt(&query, &[&id, &RStatus::Active])
            .map(|row| row.map(Solution::from_row))
    }

    /// Records a new input and clears the previous output pointer.
    pub fn set_source_path(
        mut conn: Connection,
        id: Uuid,
        path: &str,
    ) -> Result<(), postgres::Error> {
        let query = format!(
            "UPDATE {} SET input_path = $1, output_path = NULL, updt = $2, ver = ver + 1 WHERE uuid = $3 AND rstatus = $4 RETURNING uuid",
            Solution::get_table_name()
        );
        conn.query_one(
            &query,
            &[
                &path,
                &chrono::Utc::now().naive_utc(),
                &id,
                &RStatus::Active,
            ],
        )?;
        Ok(())
    }

    /// Fetches the solutions for a set of active projects in one query.
    pub fn for_projects(
        conn: &mut Connection,
        projects: &[Uuid],
    ) -> Result<Vec<Solution>, postgres::Error> {
        let query = format!(
            "SELECT * FROM {} WHERE project = ANY($1) AND rstatus = $2 ORDER BY name, uuid",
            Solution::get_table_name()
        );
        conn.query(&query, &[&projects, &RStatus::Active])
            .map(Solution::from_vec_row)
    }

    /// Records the output after validating and saving the generated layout.
    pub fn set_output_path(
        mut conn: Connection,
        id: Uuid,
        path: &str,
    ) -> Result<(), postgres::Error> {
        let query = format!(
            "UPDATE {} SET output_path = $1, updt = $2, ver = ver + 1 WHERE uuid = $3 AND rstatus = $4 RETURNING uuid",
            Solution::get_table_name()
        );
        conn.query_one(
            &query,
            &[
                &path,
                &chrono::Utc::now().naive_utc(),
                &id,
                &RStatus::Active,
            ],
        )?;
        Ok(())
    }
}

impl DaoTrait<Solution> for SolutionDao {}
impl Validate<Solution, SolutionHistory> for SolutionDao {}
