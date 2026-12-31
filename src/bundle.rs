use crate::model::*;
use serde::{Deserialize, Serialize};

#[derive(Serialize, Deserialize, Debug, PartialEq)]
pub struct Bundle { pub format: String, pub version: u32, pub created: i64, pub packages: Vec<ManagerPackage> }
pub fn export_bundle(packages: &[ManagerPackage]) -> String {
    serde_json::to_string_pretty(&Bundle { format: "newleaf-bundle".into(), version: 1,
        created: now_unix(), packages: packages.to_vec() }).unwrap_or_default()
}
pub fn import_bundle(text: &str) -> Result<Vec<ManagerPackage>, String> {
    let b: Bundle = serde_json::from_str(text).map_err(|_| "Not a NewLeaf bundle file".to_string())?;
    if b.format != "newleaf-bundle" { return Err("Not a NewLeaf bundle file".into()); }
    if b.packages.is_empty() { return Err("Bundle contains no packages".into()); }
    Ok(b.packages)
}
