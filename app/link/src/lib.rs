//! The radio's link without a window: what the app (../src) and the connector (../connector) share. No Tauri and no web
//! view here, so the connector builds on a computer that has neither.
#[cfg(all(feature = "away-test", not(debug_assertions)))]
compile_error!("away-test is for one test by the owner, in a debug build: no program that anybody is given may have it");

pub mod far;
pub mod hub;
mod near;
#[cfg(feature = "away-test")]
pub mod real;
pub mod reach;
pub mod remote;
pub mod rigctld;
pub mod road;
pub mod serial;
pub mod sound;
