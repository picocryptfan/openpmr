//! The radio's link without a window: what the app (../src) and the connector (../connector) share. No Tauri and no web
//! view here, so the connector builds on a computer that has neither.
pub mod far;
pub mod fine;
pub mod hub;
mod near;
pub mod reach;
mod pace;
pub mod remote;
pub mod rigctld;
pub mod road;
pub mod serial;
pub mod sound;
pub mod update;
