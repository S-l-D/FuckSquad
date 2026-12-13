//! Actix Web API for projects, placement solutions, and TetrIC processing.
//!
//! PostgreSQL stores metadata. Solution layouts live under `/data/<solution-id>`.
//!
//! - `GET /project/all` lists projects with their solutions.
//! - `PUT /solution/{id}/source` accepts up to 16 MiB of layout JSON as bytes.
//! - `GET /solution/{id}/source` and `GET /solution/{id}/result` read saved layouts.
//!
//! Upload processing is synchronous from the caller's point of view. TetrIC runs
//! on a blocking worker, with a default executable path of `/usr/local/bin/TetrIC`.
//! Set `TETRIC_BIN` in the API environment to select another executable.

use actix_cors::Cors;
use actix_web::{App, HttpServer, web};
use common::config::{Config, app_data::AppData};
use dotenv::dotenv;
use postgres::NoTls;
use r2d2_postgres::PostgresConnectionManager;
use std::io;

mod dao;
mod entity;
mod logic;
mod service;

#[actix_web::main]
async fn main() -> io::Result<()> {
    dotenv().ok();
    let config = Config::from_env()
        .map_err(|error| io::Error::other(format!("Cannot load API configuration: {error}")))?;
    let port =
        u16::try_from(config.server.port).map_err(|_| io::Error::other("Invalid API port"))?;
    let host = config.server.host.clone();
    let database = config
        .database
        .url
        .parse()
        .map_err(|_| io::Error::other("Invalid PostgreSQL connection URL"))?;
    let manager = PostgresConnectionManager::new(database, NoTls);
    let pool = r2d2::Pool::builder()
        .max_size(15)
        .build(manager)
        .map_err(io::Error::other)?;

    let project_name = env!("CARGO_PKG_NAME").to_owned();
    common::log::initialization_logging(project_name.clone());
    let app = web::Data::new(AppData::new(
        Some(pool.clone()),
        config,
        project_name.clone(),
        env!("CARGO_PKG_VERSION").to_owned(),
    ));
    web::block(move || {
        let mut connection = pool.get()?;
        dao::validate_all(&mut connection);
        Ok::<_, r2d2::Error>(())
    })
    .await
    .map_err(io::Error::other)?
    .map_err(io::Error::other)?;
    common::batch::log_scheduler(project_name).await;

    HttpServer::new(move || {
        let auth = common::security::GrantsMiddleware::with_extractor(common::auth::extract);
        App::new()
            .app_data(app.clone())
            .wrap(common::log::log())
            .wrap(auth)
            .wrap(Cors::permissive())
            .app_data(common::config::json_config().limit(64 * 1024))
            .configure(service::app_config)
    })
    .bind((host.as_str(), port))?
    .run()
    .await
}
