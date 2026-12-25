// NewLeaf — package managers (original implementation).
//
// Detects the package managers present on this machine, queries enabled ones
// for outdated packages with read-only commands, searches them, and runs
// install/upgrade operations. Every command is an argument array executed
// without a shell; package IDs are validated before use. All work happens
// off the UI thread through UpdateEngine jobs.
#pragma once

#include "app/Model.h"

#include <string>
#include <vector>

namespace nl {

// Catalog for this platform (enabled flags applied by caller/settings).
std::vector<PackageManager> manager_catalog();

// Probe one manager (PATH + known locations, --version with timeout).
// Blocking: call off the UI thread.
void probe_manager(PackageManager* m);

// Read-only outdated query. Returns false + error on failure.
bool manager_outdated(const PackageManager& m, std::vector<ManagerPackage>* out,
                      std::string* error);
// Search. Returns false + error on failure.
bool manager_search(const PackageManager& m, const std::string& query,
                    std::vector<ManagerPackage>* out, std::string* error);
// Install/upgrade one package. Blocking with progress callback (0..1 text).
bool manager_install(const PackageManager& m, const std::string& package_id, bool upgrade,
                     std::string* error);

// Output parsers (fixture-tested).
std::vector<ManagerPackage> parse_winget_upgrade(const std::string& out);
std::vector<ManagerPackage> parse_winget_search(const std::string& out);
std::vector<ManagerPackage> parse_scoop_status(const std::string& out);
std::vector<ManagerPackage> parse_choco_outdated(const std::string& out);
std::vector<ManagerPackage> parse_npm_outdated(const std::string& json);
std::vector<ManagerPackage> parse_pip_outdated(const std::string& json);
std::vector<ManagerPackage> parse_brew_outdated(const std::string& out);
std::vector<ManagerPackage> parse_flatpak_updates(const std::string& out);
std::vector<ManagerPackage> parse_dotnet_tools(const std::string& out);
std::vector<ManagerPackage> parse_cargo_list(const std::string& out);
std::vector<ManagerPackage> parse_generic_search(const std::string& out,
                                                 const std::string& manager_id);

// Package IDs: conservative allowlist, never shell-interpreted anyway.
bool valid_package_id(const std::string& id);

// Bundles: JSON export/import of manager packages.
std::string bundle_export(const std::vector<ManagerPackage>& packages);
bool bundle_import(const std::string& json, std::vector<ManagerPackage>* out,
                   std::string* error);

const char* manager_state_name(ManagerState s);

}  // namespace nl
