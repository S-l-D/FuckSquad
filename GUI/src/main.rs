//! Dioxus application for browsing projects and inspecting processed chip layouts.

mod components;

use components::canvas::{ChipCanvas, ViewLayout};
use components::inspector::Inspector;
use components::projects::{LayoutSelection, ProjectsPanel};
use components::SelectedObject;
use dioxus::prelude::*;

fn main() {
    dioxus::launch(App);
}

#[component]
#[allow(non_snake_case)]
fn App() -> Element {
    let mut selection = use_signal(|| None::<LayoutSelection>);
    let mut layout_resource = use_resource(move || async move {
        match selection() {
            Some(selected) => tetrislib::store::solution_layout(&selected.solution, true)
                .await
                .map(|layout| Some(ViewLayout::new(layout))),
            None => Ok::<Option<ViewLayout>, String>(None),
        }
    });
    let mut selected_id = use_signal(|| None::<SelectedObject>);

    let state = layout_resource.cloned();
    let active = selection();
    rsx! {
        document::Stylesheet { href: asset!("/assets/main.css") }
        div { class: "application",
            header { class: "app-header",
                div {
                    h1 { "Chip Layout Viewer" }
                    p { "Cell placement visualization" }
                }
                button {
                    class: "reload-button",
                    disabled: active.is_none(),
                    onclick: move |_| { selected_id.set(None); layout_resource.clear(); layout_resource.restart(); },
                    "Refresh layout"
                }
            }
            div { class: "app-body",
                ProjectsPanel {
                    selected: active.clone(),
                    onclear: move |_| { selection.set(None); selected_id.set(None); layout_resource.clear(); },
                    onselect: move |selected| {
                        selected_id.set(None);
                        layout_resource.clear();
                        if selection.peek().as_ref() == Some(&selected) {
                            // Replacing an input can produce a new layout for the same solution ID.
                            layout_resource.restart();
                        } else {
                            selection.set(Some(selected));
                        }
                    },
                }
                div { class: "layout-content",
                    if let Some(selected) = active.as_ref() {
                        div { class: "layout-heading",
                            strong { "{selected.name}" }
                            span { "Output layout" }
                        }
                    }
                    if active.is_none() {
                        div { class: "notice empty-viewer",
                            h2 { "Choose a layout" }
                            p { "Select Output under a solution to view its processed layout." }
                            p { class: "muted", "Upload an input layout when creating a solution to generate its output." }
                        }
                    } else {
                    match state {
                        None => rsx! {
                            div { class: "notice", "Loading layout…" }
                        },
                        Some(Err(message)) => rsx! {
                            div { class: "notice error",
                                h2 { "Could not load layout" }
                                p { "{message}" }
                                button { class: "tool-button", onclick: move |_| layout_resource.restart(), "Retry" }
                            }
                        },
                        Some(Ok(Some(layout))) => rsx! {
                            main { class: "workspace",
                                ChipCanvas {
                                    layout: layout.clone(),
                                    selected_object: selected_id(),
                                    on_select: move |id| selected_id.set(Some(id)),
                                }
                                Inspector { layout, selected_object: selected_id() }
                            }
                        },
                        Some(Ok(None)) => rsx! {},
                    }
                    }
                }
            }
        }
    }
}
