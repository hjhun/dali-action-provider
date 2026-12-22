#!/usr/bin/env python3
"""DEPRECATED: scaffolded the 24 packages of Wave 1 once.

The packages have been changed by hand since then and share code this script
does not know (AnnotatedViewProvider, view-gen, ScheduleRefresh, action-core and
action-ui). Running it overwrites them with the old pattern, so it needs
--overwrite-packages. Start a new package from a copy of an existing one.

Preserves apps/settings (already implemented and E2E-verified in Wave 0/1).
Generates modular src/{model,ui,provider,service,plugin}/ directories,
invokes scripts/gen_actions.py (actionc -l C++ with tidlc 3.4.8), parses
generated Impl*.h signatures to emit exact FG/BG ServiceBase providers,
wires Option A rpc-port plugin IPC bridge for all TPK-bundled plugins,
and writes packages_plan.json for batch signing & installation.
"""

from __future__ import annotations

import argparse
import json
import re
import shutil
import subprocess
import sys
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

import host_paths

REPO_ROOT = Path(__file__).resolve().parent.parent
CATALOG_DIR = host_paths.default_catalog_dir()
ACTIONC_BIN = host_paths.from_env(
    "ACTIONC_BIN",
    Path.home()
    / "samba/agent/workspace/tidl/build/tools/action-toolchain/actionc/actionc",
)
SCRATCH_DIR = host_paths.from_env("TMPDIR", REPO_ROOT / ".work/scaffold")

COMMON_VIEW_ACTIONS = [
    "Common_Tizen.Action.View_FindById",
    "Common_Tizen.Action.View_GetAnnotatedViews",
    "Common_Tizen.Action.View_GetFocusedView",
]

PLATFORM_PRIVS = {
    "http://tizen.org/privilege/appmanager.kill",
    "http://tizen.org/privilege/packagemanager.admin",
    "http://tizen.org/privilege/systemsettings.admin",
    "http://tizen.org/privilege/keymanager.admin",
    "http://tizen.org/privilege/volume.set",
    "http://tizen.org/privilege/display",
    "http://tizen.org/privilege/internal/default/platform",
}


@dataclass
class PkgSpec:
    slug: str
    pkgid: str
    label: str
    subtitle: str
    kind: str  # "tpk" or "rpk"
    has_ui: bool
    has_svc: bool
    tidl_category: str | None = None
    plugin_categories: list[str] = field(default_factory=list)
    force_profile: str | None = None
    wave: str = "W2"


SPECS: list[PkgSpec] = [
    # Settings is included in plan output only (never overwritten)
    PkgSpec(
        "calendar",
        "org.tizen.calendar",
        "Calendar",
        "Events & Schedules",
        "tpk",
        True,
        True,
        "Tizen.Action.Calendar",
        [],
        "platform",
        "W2",
    ),
    PkgSpec(
        "reminder",
        "org.tizen.reminder",
        "Reminder",
        "Tasks & Alerts",
        "tpk",
        True,
        True,
        "Tizen.Action.Reminder",
        [],
        "platform",
        "W2",
    ),
    PkgSpec(
        "photo",
        "org.tizen.photo",
        "Photo",
        "Gallery & Storage Share",
        "tpk",
        True,
        True,
        "Tizen.Action.Photo",
        ["Tizen.Action.Photo"],
        None,
        "W2",
    ),
    PkgSpec(
        "health",
        "org.tizen.health",
        "Health",
        "Wellness & Metrics",
        "tpk",
        True,
        True,
        "Tizen.Action.Health",
        [],
        None,
        "W2",
    ),
    PkgSpec(
        "music",
        "org.tizen.music",
        "Music",
        "Audio Library & Playback",
        "tpk",
        True,
        True,
        "Tizen.Action.Music",
        [],
        None,
        "W3",
    ),
    PkgSpec(
        "video",
        "org.tizen.video",
        "Video",
        "Video, Media & Content",
        "tpk",
        True,
        True,
        "Tizen.Action.Video",
        ["Tizen.Action.Media", "Tizen.Action.Content"],
        "platform",
        "W3",
    ),
    PkgSpec(
        "broadcast",
        "org.tizen.broadcast",
        "Broadcast",
        "Live TV, Channels & PVR",
        "tpk",
        True,
        True,
        "Tizen.Action.Broadcast",
        ["Tizen.Action.Broadcast"],
        "platform",
        "W3",
    ),
    PkgSpec(
        "art",
        "org.tizen.art",
        "Art",
        "Art Mode & Gallery",
        "tpk",
        True,
        True,
        "Tizen.Action.Art",
        ["Tizen.Action.Art"],
        "platform",
        "W3",
    ),
    PkgSpec(
        "camera",
        "org.tizen.camera",
        "Camera",
        "Capture & Lens Control",
        "tpk",
        True,
        True,
        "Tizen.Action.Camera",
        [],
        "platform",
        "W3",
    ),
    PkgSpec(
        "iot",
        "org.tizen.iot",
        "IoT",
        "Smart Home Devices",
        "tpk",
        True,
        True,
        "Tizen.Action.IoT",
        [],
        None,
        "W4",
    ),
    PkgSpec(
        "gaming",
        "org.tizen.gaming",
        "Gaming",
        "Game Hub & Performance",
        "tpk",
        True,
        True,
        "Tizen.Action.Gaming",
        [],
        "platform",
        "W4",
    ),
    PkgSpec(
        "multiview",
        "org.tizen.multiview",
        "MultiView",
        "Split Screen & Layout",
        "tpk",
        True,
        True,
        "Tizen.Action.MultiView",
        [],
        "platform",
        "W4",
    ),
    PkgSpec(
        "browser",
        "org.tizen.browser",
        "Browser",
        "Web Tabs & Navigation",
        "tpk",
        True,
        True,
        "Tizen.Action.Browser",
        [],
        None,
        "W4",
    ),
    PkgSpec(
        "screenshare",
        "org.tizen.screenshare",
        "ScreenShare",
        "Mirroring & Cast",
        "tpk",
        True,
        False,
        "Tizen.Action.ScreenShare",
        [],
        None,
        "W4",
    ),
    PkgSpec(
        "system",
        "org.tizen.system",
        "System",
        "Volume & Speaker Control",
        "tpk",
        True,
        True,
        "Tizen.Action.System",
        ["Tizen.Action.System"],
        "platform",
        "W5",
    ),
    PkgSpec(
        "appaccount",
        "org.tizen.appaccount",
        "AppAccount",
        "Linked App Accounts",
        "tpk",
        True,
        True,
        "Tizen.Action.AppAccount",
        [],
        None,
        "W5",
    ),
    PkgSpec(
        "profile",
        "org.tizen.profile",
        "Profile",
        "User Profiles & Preferences",
        "tpk",
        True,
        True,
        "Tizen.Action.Profile",
        [],
        "platform",
        "W5",
    ),
    PkgSpec(
        "context",
        "org.tizen.context",
        "Context",
        "Background Context Service",
        "tpk",
        False,
        True,
        "Tizen.Action.Context",
        ["Tizen.Action.Context"],
        "platform",
        "W5",
    ),
    PkgSpec(
        "home",
        "org.tizen.home",
        "Home",
        "Home Dashboard",
        "tpk",
        True,
        False,
        "Tizen.Action.Home",
        [],
        "platform",
        "W5",
    ),
    PkgSpec(
        "presentation",
        "org.tizen.presentation",
        "Presentation",
        "Notifications & Cards",
        "tpk",
        True,
        False,
        "Tizen.Action.Presentation",
        [],
        "platform",
        "W5",
    ),
    PkgSpec(
        "securitycenter",
        "org.tizen.securitycenter",
        "SecurityCenter",
        "Privacy & Security Status",
        "tpk",
        True,
        False,
        None,
        ["SecurityCenter.Action.Security"],
        "partner",
        "W5",
    ),
    # 3 Plugin-only RPKs
    PkgSpec(
        "app",
        "org.tizen.plugin.app",
        "App Plugin",
        "App Management Plugin RPK",
        "rpk",
        False,
        False,
        None,
        ["Tizen.Action.App"],
        "platform",
        "W5",
    ),
    PkgSpec(
        "control",
        "org.tizen.plugin.control",
        "Control Plugin",
        "Device Control Plugin RPK",
        "rpk",
        False,
        False,
        None,
        ["Tizen.Action.Control"],
        "partner",
        "W5",
    ),
    PkgSpec(
        "screen",
        "org.tizen.plugin.screen",
        "Screen Plugin",
        "Screen Analysis Plugin RPK",
        "rpk",
        False,
        False,
        None,
        ["Tizen.Action.Screen"],
        "platform",
        "W5",
    ),
]


def load_action_seq() -> dict[str, list[str]]:
    seq: dict[str, list[str]] = {}
    cur: str | None = None
    for raw in (CATALOG_DIR / "action.seq").read_text(encoding="utf-8").splitlines():
        line = raw.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("[") and line.endswith("]"):
            cur = line[1:-1]
            seq[cur] = []
        elif cur:
            seq[cur].append(line.split()[0])
    return seq


def load_tidl_actions(
    category: str, seq: dict[str, list[str]]
) -> tuple[list[dict], list[dict]]:
    fg, bg = [], []
    for name in seq.get(category, []):
        p = CATALOG_DIR / "actions" / f"{name}.action"
        if not p.is_file():
            continue
        d = json.loads(p.read_text(encoding="utf-8"))
        if d.get("agentVisible") is False:
            continue
        d["_file"] = p
        if str(d.get("allowedBackground", "false")).lower() == "true":
            bg.append(d)
        else:
            fg.append(d)
    return fg, bg


def load_plugin_actions(categories: list[str]) -> list[dict]:
    if not categories:
        return []
    cat_set = set(categories)
    items = []
    for p in sorted((CATALOG_DIR / "plugin-actions").glob("*.action")):
        d = json.loads(p.read_text(encoding="utf-8"))
        if d.get("agentVisible") is False:
            continue
        if d.get("category") in cat_set:
            d["_file"] = p
            items.append(d)
    return items


def run_codegen(category: str, out_prefix: Path) -> None:
    cmd = [
        sys.executable,
        str(REPO_ROOT / "scripts" / "gen_actions.py"),
        "--actionc",
        str(ACTIONC_BIN),
        "--category",
        category,
        "--scratch-dir",
        str(SCRATCH_DIR),
        "--output",
        str(out_prefix),
    ]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stdout + r.stderr)
        raise RuntimeError(f"gen_actions.py failed for {category}")


def qualify_type(raw: str, ns: str, stub: str) -> str:
    # Qualify generated TizenEntity* / enum / event types inside rpc_port::<ns>.
    s = raw.strip()

    def repl(m: re.Match) -> str:
        tok = m.group(0)
        if tok.startswith("TizenEntity"):
            return f"rpc_port::{ns}::{tok}"
        if tok.endswith("Event"):
            return f"rpc_port::{ns}::stub::{stub}::{tok}"
        return tok

    return re.sub(r"\b(?:TizenEntity\w+|\w+Event)\b", repl, s)


def parse_generated_methods(
    header_path: Path,
) -> tuple[str, str, list[tuple[str, str, str]]]:
    text = header_path.read_text(encoding="utf-8")
    ns = re.search(r"namespace\s+rpc_port\s*\{\s*namespace\s+(\w+)", text).group(1)
    stub = re.search(r"class\s+(TizenAction\w+)\s*:", text).group(1)
    on_term = text.find("virtual void OnTerminate() = 0;")
    body = text[on_term:]
    end = body.find("\n   protected:")
    if end == -1:
        end = body.find("\n   private:")
    body = body[:end] if end != -1 else body

    methods: list[tuple[str, str, str]] = []
    for m in re.finditer(
        r"virtual\s+([\w:<>]+)\s+(\w+)\s*\((.*?)\)\s*=\s*0;", body, re.S
    ):
        ret, name, params = m.group(1), m.group(2), " ".join(m.group(3).split())
        if name in ("OnCreate", "OnTerminate"):
            continue
        methods.append((ret, name, params))
    return ns, stub, methods


def split_top_level_params(params: str) -> list[str]:
    if not params.strip():
        return []
    out, cur, depth = [], [], 0
    for ch in params:
        if ch == "<":
            depth += 1
        elif ch == ">":
            depth -= 1
        elif ch == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
            continue
        cur.append(ch)
    if cur:
        out.append("".join(cur).strip())
    return out


def strip_param_name(param: str, ns: str, stub: str) -> str:
    # Split off trailing identifier while keeping template args / & intact.
    m = re.match(r"^(.*\S)\s+(\w+)$", param.strip())
    if not m:
        return qualify_type(param, ns, stub)
    typ = qualify_type(m.group(1), ns, stub)
    return f"{typ} /*{m.group(2)}*/"


def method_param_names(params: str) -> list[tuple[str, str]]:
    res = []
    for p in split_top_level_params(params):
        m = re.match(r"^(.*\S)\s+(\w+)$", p.strip())
        if m:
            res.append((m.group(1).strip(), m.group(2).strip()))
    return res


def detect_profile(spec: PkgSpec, privs: set[str], pprivs: set[str]) -> str:
    if spec.force_profile:
        return spec.force_profile
    if "platform" in pprivs or any(p in PLATFORM_PRIVS for p in privs):
        return "platform"
    if "partner" in pprivs or any(
        p
        in {
            "http://tizen.org/privilege/datasharing",
            "http://tizen.org/privilege/appmanager.launch",
            "http://tizen.org/privilege/bluetooth.admin",
        }
        for p in privs
    ):
        return "partner"
    return "public"


def render_model_h(slug: str, ns_name: str, label: str) -> str:
    return f"""#pragma once

#include <string>
#include <vector>

#include "action_common/state_store.h"

namespace {ns_name} {{

struct ActionLogEntry {{
  std::string action_name;
  std::string detail;
  std::string updated_at;
}};

// Shared SQLite WAL domain store for {label}.
class {slug.capitalize()}Model {{
 public:
  explicit {slug.capitalize()}Model(action_common::StateStore& store);

  bool EnsureSeeded();
  bool RecordAction(const std::string& action_name, const std::string& detail);
  std::string LastAction() const;
  std::string LastDetail() const;
  int ActionCount() const;
  std::vector<ActionLogEntry> RecentActions(int limit = 10) const;

 private:
  action_common::StateStore& store_;
}};

}}  // namespace {ns_name}
"""


def render_model_cc(slug: str, ns_name: str, label: str) -> str:
    cls = f"{slug.capitalize()}Model"
    return f"""#include "model/{slug}_model.h"

#include <sqlite3.h>

namespace {ns_name} {{
namespace {{

constexpr const char kSchemaSql[] = R"(
CREATE TABLE IF NOT EXISTS action_log (
  id          INTEGER PRIMARY KEY AUTOINCREMENT,
  action_name TEXT NOT NULL,
  detail      TEXT NOT NULL,
  updated_at  TEXT NOT NULL DEFAULT (datetime('now'))
);
)";

std::string ReadColText(sqlite3_stmt* stmt, int col) {{
  const unsigned char* txt = sqlite3_column_text(stmt, col);
  const int len = sqlite3_column_bytes(stmt, col);
  if (!txt || len <= 0) {{
    return {{}};
  }}
  return std::string(reinterpret_cast<const char*>(txt),
                     static_cast<size_t>(len));
}}

}}  // namespace

{cls}::{cls}(action_common::StateStore& store) : store_(store) {{}}

bool {cls}::EnsureSeeded() {{
  if (!store_.IsOpen()) {{
    return false;
  }}
  if (!store_.Exec(kSchemaSql)) {{
    return false;
  }}
  if (store_.GetValue("{slug}.seeded") == "1") {{
    return true;
  }}
  return store_.RunInTransaction([](action_common::StateStore& s) {{
    return s.Exec(
        "INSERT OR REPLACE INTO kv_store(key, value) VALUES "
        "('{slug}.seeded', '1'),"
        "('{slug}.last_action', 'ready'),"
        "('{slug}.last_detail', '{label} One UI initialized'),"
        "('{slug}.action_count', '0');");
  }});
}}

bool {cls}::RecordAction(const std::string& action_name,
                         const std::string& detail) {{
  const int next_count = ActionCount() + 1;
  return store_.RunInTransaction([&](action_common::StateStore& s) {{
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(
            s.Handle(),
            "INSERT INTO action_log(action_name, detail) VALUES (?1, ?2);",
            -1, &stmt, nullptr) != SQLITE_OK) {{
      return false;
    }}
    sqlite3_bind_text(stmt, 1, action_name.c_str(),
                      static_cast<int>(action_name.size()), SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, detail.c_str(),
                      static_cast<int>(detail.size()), SQLITE_TRANSIENT);
    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {{
      return false;
    }}
    auto upsert = [&](const char* k, const std::string& v) -> bool {{
      sqlite3_stmt* kv = nullptr;
      if (sqlite3_prepare_v2(
              s.Handle(),
              "INSERT OR REPLACE INTO kv_store(key, value) VALUES (?1, ?2);",
              -1, &kv, nullptr) != SQLITE_OK) {{
        return false;
      }}
      sqlite3_bind_text(kv, 1, k, -1, SQLITE_TRANSIENT);
      sqlite3_bind_text(kv, 2, v.c_str(), static_cast<int>(v.size()),
                        SQLITE_TRANSIENT);
      const int r = sqlite3_step(kv);
      sqlite3_finalize(kv);
      return r == SQLITE_DONE;
    }};
    return upsert("{slug}.last_action", action_name) &&
           upsert("{slug}.last_detail", detail) &&
           upsert("{slug}.action_count", std::to_string(next_count));
  }});
}}

std::string {cls}::LastAction() const {{
  return store_.GetValue("{slug}.last_action").value_or("ready");
}}

std::string {cls}::LastDetail() const {{
  return store_.GetValue("{slug}.last_detail").value_or("{label} ready");
}}

int {cls}::ActionCount() const {{
  const auto val = store_.GetValue("{slug}.action_count");
  if (!val.has_value() || val->empty()) {{
    return 0;
  }}
  return std::atoi(val->c_str());
}}

std::vector<ActionLogEntry> {cls}::RecentActions(int limit) const {{
  std::vector<ActionLogEntry> out;
  sqlite3* db = store_.Handle();
  if (!db) {{
    return out;
  }}
  sqlite3_stmt* stmt = nullptr;
  const char* sql =
      "SELECT action_name, detail, updated_at FROM action_log "
      "ORDER BY id DESC LIMIT ?1;";
  if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) {{
    return out;
  }}
  sqlite3_bind_int(stmt, 1, limit);
  while (sqlite3_step(stmt) == SQLITE_ROW) {{
    out.push_back({{ReadColText(stmt, 0), ReadColText(stmt, 1),
                   ReadColText(stmt, 2)}});
  }}
  sqlite3_finalize(stmt);
  return out;
}}

}}  // namespace {ns_name}
"""


def render_provider_h(
    spec: PkgSpec,
    ns_name: str,
    role: str,  # "fg" or "bg"
    header_file: str,
    gen_ns: str,
    stub_cls: str,
    methods: list[tuple[str, str, str]],
    owned_methods: set[str],
    other_pkg: str,
) -> str:
    cls_prefix = f"{spec.slug.capitalize()}{role.capitalize()}"
    model_cls = f"{spec.slug.capitalize()}Model"
    stub_full = f"rpc_port::{gen_ns}::stub::{stub_cls}"
    ret_type_full = f"rpc_port::{gen_ns}::TizenEntityStatus"

    lines = [
        "#pragma once",
        "",
        "#include <functional>",
        "#include <memory>",
        "#include <string>",
        "#include <vector>",
        "",
        f'#include "{header_file}"',
        f'#include "model/{spec.slug}_model.h"',
        "",
        f"namespace {ns_name} {{",
        "",
        f"class {cls_prefix}ActionService final : public {stub_full}::ServiceBase {{",
        " public:",
        f"  {cls_prefix}ActionService(std::string sender, std::string instance,",
        f"                          {model_cls}& model,",
        "                          std::function<void(const std::string&)> on_change = {})",
        f"      : {stub_full}::ServiceBase(std::move(sender), std::move(instance)),",
        "        model_(model),",
        "        on_change_(std::move(on_change)) {}",
        "",
        "  void OnCreate() override {}",
        "  void OnTerminate() override {}",
        "",
    ]

    for ret, name, params in methods:
        ret_q = qualify_type(ret, gen_ns, stub_cls)
        plist = split_top_level_params(params)
        if name in owned_methods:
            named_params = ", ".join(
                f"{qualify_type(t, gen_ns, stub_cls)} {n}"
                for t, n in method_param_names(params)
            )
            lines.append(f"  {ret_q} {name}({named_params}) override {{")
            for t, n in method_param_names(params):
                lines.append(f"    (void){n};")
            lines.append(
                f'    model_.RecordAction("{role}:{name}", "Scaffold Wave 1 OK");'
            )
            lines.append(f'    if (on_change_) {{ on_change_("{name}"); }}')
            if ret_q == ret_type_full:
                lines.append('    return {true, ""};')
            else:
                lines.append(f"    return {ret_q}{{}};")
            lines.append("  }")
        else:
            anon_params = ", ".join(
                strip_param_name(p, gen_ns, stub_cls) for p in plist
            )
            lines.append(f"  {ret_q} {name}({anon_params}) override {{")
            if ret_q == ret_type_full:
                lines.append(f'    return {{false, "Handled by {other_pkg}"}};')
            else:
                lines.append(f"    return {ret_q}{{}};")
            lines.append("  }")

    lines += [
        "",
        " private:",
        f"  {model_cls}& model_;",
        "  std::function<void(const std::string&)> on_change_;",
        "};",
        "",
        f"class {cls_prefix}Factory final : public {stub_full}::ServiceBase::Factory {{",
        " public:",
        f"  explicit {cls_prefix}Factory({model_cls}& model,",
        "                              std::function<void(const std::string&)> on_change = {})",
        "      : model_(model), on_change_(std::move(on_change)) {}",
        "",
        f"  std::unique_ptr<{stub_full}::ServiceBase> CreateService(",
        "      std::string sender, std::string instance) override {",
        f"    return std::make_unique<{cls_prefix}ActionService>(",
        "        std::move(sender), std::move(instance), model_, on_change_);",
        "  }",
        "",
        " private:",
        f"  {model_cls}& model_;",
        "  std::function<void(const std::string&)> on_change_;",
        "};",
        "",
        f"}}  // namespace {ns_name}",
        "",
    ]
    return "\n".join(lines)


def render_view_provider_h(spec: PkgSpec, ns_name: str) -> str:
    cls = f"{spec.slug.capitalize()}View"
    return f"""#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "ImplView.h"
#include "action_common/annotated_view_registry.h"

namespace {ns_name} {{

inline rpc_port::implview::TizenEntityView ToEntityView(
    const action_common::AnnotatedViewEntry& e) {{
  rpc_port::implview::TizenEntityView v;
  v.SetId(e.id);
  if (!e.extra.empty()) {{
    v.SetExtra(e.extra);
  }}
  v.SetType(e.type);
  v.SetDescription(e.description);
  v.SetScreenBounds(rpc_port::implview::ScreenBounds(
      e.screen_bounds.x, e.screen_bounds.y, e.screen_bounds.width,
      e.screen_bounds.height));
  v.SetWindowBounds(rpc_port::implview::WindowBounds(
      e.window_bounds.x, e.window_bounds.y, e.window_bounds.width,
      e.window_bounds.height));
  v.SetIsFocused(e.is_focused);
  v.SetIsEnabled(e.is_enabled);
  v.SetAnnotation(rpc_port::implview::Annotation(
      e.annotation_name, e.annotation_role, e.annotation_value));
  return v;
}}

class {cls}Service final : public rpc_port::implview::stub::TizenActionView::ServiceBase {{
 public:
  {cls}Service(std::string sender, std::string instance,
               action_common::AnnotatedViewRegistry& registry)
      : rpc_port::implview::stub::TizenActionView::ServiceBase(
            std::move(sender), std::move(instance)),
        registry_(registry) {{}}

  void OnCreate() override {{}}
  void OnTerminate() override {{}}

  rpc_port::implview::TizenEntityStatus FindById(
      std::string id, rpc_port::implview::TizenEntityView& view) override {{
    const auto res = registry_.FindById(id);
    if (!res.success || !res.view.has_value()) {{
      return {{false, res.reason}};
    }}
    view = ToEntityView(*res.view);
    return {{true, ""}};
  }}

  rpc_port::implview::TizenEntityStatus GetAnnotatedViews(
      std::vector<rpc_port::implview::TizenEntityView>& views) override {{
    views.clear();
    for (const auto& e : registry_.GetAnnotatedViews()) {{
      views.push_back(ToEntityView(e));
    }}
    return {{true, ""}};
  }}

  rpc_port::implview::TizenEntityStatus GetFocusedView(
      rpc_port::implview::TizenEntityView& view) override {{
    const auto res = registry_.GetFocusedView();
    if (!res.success || !res.view.has_value()) {{
      return {{false, res.reason}};
    }}
    view = ToEntityView(*res.view);
    return {{true, ""}};
  }}

  rpc_port::implview::TizenEntityStatus GetScreenSummary(
      std::optional<rpc_port::implview::TizenEntityScreenSummary>& screen) override {{
    screen.reset();
    return {{false, "GetScreenSummary is not enabled"}};
  }}

 private:
  action_common::AnnotatedViewRegistry& registry_;
}};

class {cls}Factory final : public rpc_port::implview::stub::TizenActionView::ServiceBase::Factory {{
 public:
  explicit {cls}Factory(action_common::AnnotatedViewRegistry& registry)
      : registry_(registry) {{}}

  std::unique_ptr<rpc_port::implview::stub::TizenActionView::ServiceBase>
  CreateService(std::string sender, std::string instance) override {{
    return std::make_unique<{cls}Service>(
        std::move(sender), std::move(instance), registry_);
  }}

 private:
  action_common::AnnotatedViewRegistry& registry_;
}};

}}  // namespace {ns_name}
"""


def render_ui_main(
    spec: PkgSpec,
    ns_name: str,
    fg_actions: list[dict],
    bg_actions: list[dict],
    plugin_actions: list[dict],
    stub_cls: str | None,
    gen_ns: str | None,
) -> str:
    cap = spec.slug.capitalize()
    log_tag = f"DALI_{spec.slug.upper()}_UI"
    has_tidl = spec.tidl_category is not None
    includes = [
        "#include <app_control.h>",
        "#include <dali/public-api/signals/connection-tracker.h>",
        "#include <dlog.h>",
        "",
        "#include <cstdlib>",
        "#include <memory>",
        "#include <string>",
        "#include <vector>",
        "",
        '#include "action_common/oneui_app_base.h"',
        f'#include "model/{spec.slug}_model.h"',
        '#include "oneui_dali/components.h"',
        f'#include "provider/{spec.slug}_view_provider.h"',
    ]
    if has_tidl:
        includes.append(f'#include "provider/{spec.slug}_fg_provider.h"')

    summary_items = []
    for a in fg_actions:
        summary_items.append((a["name"].split("_", 1)[-1], "FG TIDL (UI)"))
    for a in bg_actions:
        summary_items.append((a["name"].split("_", 1)[-1], "BG TIDL (Service)"))
    for p in plugin_actions:
        summary_items.append(
            (p["name"].split("_", 1)[-1], f"{p.get('type', 'plugin')}")
        )
    rows_cpp = "\n".join(f'    {{"{n}", "{k}"}},' for n, k in summary_items[:12])

    tidl_member = (
        f"  std::unique_ptr<rpc_port::{gen_ns}::stub::{stub_cls}> tidl_stub_;"
        if has_tidl
        else ""
    )
    tidl_listen = (
        f"""    tidl_stub_ = std::make_unique<rpc_port::{gen_ns}::stub::{stub_cls}>();
    tidl_stub_->Listen(std::make_shared<{ns_name}::{cap}FgFactory>(
        *model_, [this](const std::string& act) {{
          scaffold_->SetStatusText("Action: " + act);
          RefreshContent();
        }}));"""
        if has_tidl
        else ""
    )
    appctrl_block = ""
    if spec.slug == "securitycenter":
        appctrl_block = """  void OnControl(app_control_h control) override {
    action_common::OneUiAppBase::OnControl(control);
    if (!control || !model_) {
      return;
    }
    char* action_name = nullptr;
    if (app_control_get_extra_data(control, "action", &action_name) ==
            APP_CONTROL_ERROR_NONE &&
        action_name != nullptr) {
      const std::string act(action_name);
      std::free(action_name);
      model_->RecordAction(act, "AppControl handled");
      app_control_h reply = nullptr;
      if (app_control_create(&reply) == APP_CONTROL_ERROR_NONE && reply) {
        const std::string json =
            R"({"return":{"Success":true,"Reason":""},"status":"OK"})";
        app_control_add_extra_data(reply, "__K_ACTION_RESULT", json.c_str());
        app_control_reply_to_launch_request(reply, control,
                                            APP_CONTROL_RESULT_SUCCEEDED);
        app_control_destroy(reply);
      }
      RefreshContent();
    }
  }
"""

    return (
        "\n".join(includes)
        + f"""

namespace {{

constexpr const char* kPkgId = "{spec.pkgid}";
constexpr const char* kLogTag = "{log_tag}";

struct CatalogRow {{
  const char* name;
  const char* kind;
}};

constexpr CatalogRow kRows[] = {{
{rows_cpp}
}};

class {cap}UiApp final : public action_common::OneUiAppBase,
                         public Dali::ConnectionTracker {{
 public:
  {cap}UiApp(int argc, char** argv)
      : action_common::OneUiAppBase(argc, argv, kPkgId,
                                    oneui_dali::OneUiTheme::kLight) {{
    ConfigureOneUi();
  }}

 protected:
  bool OnUiCreate() override {{
    model_ = std::make_unique<{ns_name}::{cap}Model>(Store());
    if (!model_->EnsureSeeded()) {{
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }}

    auto window = GetDefaultWindow();
    scaffold_ = std::make_unique<oneui_dali::OneUiScaffold>(
        Tokens(), "{spec.label}", "{spec.subtitle}");

    status_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Provider Status");
    actions_card_ =
        std::make_unique<oneui_dali::OneUiCard>(Tokens(), "Registered Actions");
    scaffold_->Content().Add(status_card_->Root());
    scaffold_->Content().Add(actions_card_->Root());

    window.Maximize(true);
    window.Add(scaffold_->Root());
    window.Show();
    scaffold_->BindWindowResize(window, nullptr);

    RefreshContent();

    view_stub_ = std::make_unique<rpc_port::implview::stub::TizenActionView>();
    view_stub_->Listen(std::make_shared<{ns_name}::{cap}ViewFactory>(ViewRegistry()));

{tidl_listen}

    dlog_print(DLOG_INFO, kLogTag, "%s UI ready", kPkgId);
    return true;
  }}

  void OnExternalStateChanged() override {{ RefreshContent(); }}
  void OnLocaleUpdated() override {{ RefreshContent(); }}

{appctrl_block}

 private:
  void RefreshContent() {{
    if (!model_ || !status_card_ || !actions_card_) {{
      return;
    }}
    scaffold_->SetSubtitle("{spec.subtitle}  |  Last: " + model_->LastAction());

    status_card_->ClearItems();
    oneui_dali::OneUiListItem summary(
        Tokens(), {{"Package", "{spec.pkgid}",
                    std::to_string(model_->ActionCount()) + " calls", false,
                    false, false, "{spec.slug}.status.summary"}});
    status_card_->AddChild(summary.Root());

    actions_card_->ClearItems();
    for (const auto& r : kRows) {{
      oneui_dali::OneUiListItem row(
          Tokens(), {{r.name, r.kind, "Ready", false, false, true,
                      std::string("{spec.slug}.action.") + r.name}});
      actions_card_->AddChild(row.Root());
    }}

    ViewRegistry().Clear();
    ViewRegistry().Register({{"{spec.slug}.header",
                             "",
                             "Header",
                             "{spec.label} One UI header",
                             {{24, 16, 976, 64}},
                             {{24, 16, 976, 64}},
                             false,
                             true,
                             "{spec.label}",
                             "header",
                             "",
                             ""}});
    ViewRegistry().Register({{"{spec.slug}.status.summary",
                             "",
                             "ListItem",
                             "Synced package status summary",
                             {{24, 100, 976, 64}},
                             {{24, 100, 976, 64}},
                             true,
                             true,
                             "Package Status",
                             "listitem",
                             model_->LastAction(),
                             ""}});
  }}

  std::unique_ptr<{ns_name}::{cap}Model> model_;
  std::unique_ptr<oneui_dali::OneUiScaffold> scaffold_;
  std::unique_ptr<oneui_dali::OneUiCard> status_card_;
  std::unique_ptr<oneui_dali::OneUiCard> actions_card_;
  std::unique_ptr<rpc_port::implview::stub::TizenActionView> view_stub_;
{tidl_member}
}};

}}  // namespace

int main(int argc, char** argv) {{
  {cap}UiApp app(argc, argv);
  return app.Run();
}}
"""
    )


def render_plugin_handler_h(spec: PkgSpec, ns_name: str) -> str:
    return f"""#pragma once

#include "model/{spec.slug}_model.h"
#include "plugin_common/plugin_abi.h"

namespace {ns_name} {{

plugin_common::PluginResponse Handle{spec.slug.capitalize()}PluginAction(
    {spec.slug.capitalize()}Model& model,
    const plugin_common::PluginRequest& req);

}}  // namespace {ns_name}
"""


def render_plugin_handler_cc(
    spec: PkgSpec, ns_name: str, plugin_actions: list[dict]
) -> str:
    cap = spec.slug.capitalize()
    cases = []
    for p in plugin_actions:
        name = p["name"]
        cases.append(f"""  if (req.action_name == "{name}") {{
    model.RecordAction("{name}", "Plugin IPC bridge Wave 1");
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "{name}";
    return plugin_common::PluginResponse::Ok(payload);
  }}""")
    body = "\n".join(cases)
    return f"""#include "plugin/{spec.slug}_plugin_handler.h"

namespace {ns_name} {{

plugin_common::PluginResponse Handle{cap}PluginAction(
    {cap}Model& model, const plugin_common::PluginRequest& req) {{
{body}
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}}

}}  // namespace {ns_name}
"""


def render_tpk_plugin_shim(service_appid: str) -> str:
    return f"""#include "plugin_common/plugin_bridge_client.h"

namespace {{
constexpr const char* kServiceAppId = "{service_appid}";
}}

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {{
  return plugin_common::ForwardPluginAction(kServiceAppId, action_model_json,
                                            result);
}}
"""


def render_rpk_plugin_impl(spec: PkgSpec, plugin_actions: list[dict]) -> str:
    cases = []
    for p in plugin_actions:
        name = p["name"]
        cases.append(f"""  if (req.action_name == "{name}") {{
    Json::Value payload(Json::objectValue);
    payload["status"] = "OK";
    payload["action"] = "{name}";
    return plugin_common::PluginResponse::Ok(payload);
  }}""")
    body = "\n".join(cases)
    return f"""#include "plugin_common/plugin_abi.h"

namespace {{

plugin_common::PluginResponse Handle(const plugin_common::PluginRequest& req) {{
{body}
  return plugin_common::PluginResponse::Error("Unsupported action: " +
                                              req.action_name);
}}

}}  // namespace

extern "C" __attribute__((visibility("default"))) int TIZEN_ACTION_EXECUTE(
    const char* action_model_json, char** result) {{
  return plugin_common::ExecutePluginAction(action_model_json, result, Handle);
}}
"""


def render_service_main(
    spec: PkgSpec,
    ns_name: str,
    gen_ns: str,
    stub_cls: str,
    has_plugins: bool,
) -> str:
    cap = spec.slug.capitalize()
    log_tag = f"DALI_{spec.slug.upper()}_SVC"
    plugin_inc = (
        f'#include "plugin/{spec.slug}_plugin_handler.h"\n' if has_plugins else ""
    )
    plugin_enable = (
        f"""    if (!EnablePluginBridge([this](const plugin_common::PluginRequest& req) {{
          return {ns_name}::Handle{cap}PluginAction(*model_, req);
        }})) {{
      dlog_print(DLOG_ERROR, kLogTag, "Failed to start plugin IPC bridge");
      return false;
    }}"""
        if has_plugins
        else ""
    )
    return f"""#include <dlog.h>

#include <memory>

#include "model/{spec.slug}_model.h"
{plugin_inc}#include "provider/{spec.slug}_bg_provider.h"
#include "service_common/service_app_base.h"

namespace {{

constexpr const char* kPkgId = "{spec.pkgid}";
constexpr const char* kLogTag = "{log_tag}";

class {cap}ServiceApp final : public service_common::ServiceAppBase {{
 public:
  {cap}ServiceApp() : service_common::ServiceAppBase(kPkgId) {{}}

 protected:
  bool OnServiceCreate() override {{
    model_ = std::make_unique<{ns_name}::{cap}Model>(Store());
    if (!model_->EnsureSeeded()) {{
      dlog_print(DLOG_ERROR, kLogTag, "Failed to seed model");
      return false;
    }}
    stub_ = std::make_unique<rpc_port::{gen_ns}::stub::{stub_cls}>();
    stub_->Listen(std::make_shared<{ns_name}::{cap}BgFactory>(*model_));
{plugin_enable}
    dlog_print(DLOG_INFO, kLogTag, "%s.service ready", kPkgId);
    return true;
  }}

  void OnServiceTerminate() override {{
    stub_.reset();
    model_.reset();
  }}

 private:
  std::unique_ptr<{ns_name}::{cap}Model> model_;
  std::unique_ptr<rpc_port::{gen_ns}::stub::{stub_cls}> stub_;
}};

}}  // namespace

int main(int argc, char** argv) {{
  {cap}ServiceApp svc;
  return svc.Run(argc, argv);
}}
"""


def render_manifest_tpk(
    spec: PkgSpec,
    fg_actions: list[dict],
    bg_actions: list[dict],
    plugin_actions: list[dict],
    privs: list[str],
) -> str:
    lines = [
        '<?xml version="1.0" encoding="utf-8"?>',
        f'<manifest xmlns="http://tizen.org/ns/packages" api-version="10.0" package="{spec.pkgid}" version="0.1.0">',
        '    <profile name="common"/>',
        f"    <label>{spec.label}</label>",
        "",
    ]
    if spec.has_ui:
        lines.append(
            f'    <ui-application appid="{spec.pkgid}" exec="dali-{spec.slug}-ui" type="capp" multiple="false" taskmanage="true" nodisplay="false" launch_mode="single">'
        )
        lines.append(f"        <label>{spec.label}</label>")
        for p in plugin_actions:
            lines.append(
                f'        <metadata key="http://tizen.org/metadata/action" value="{p["_file"].name}"/>'
            )
        for v in COMMON_VIEW_ACTIONS:
            lines.append(
                f'        <metadata key="http://tizen.org/metadata/action/provider" value="{v}"/>'
            )
        for a in fg_actions:
            lines.append(
                f'        <metadata key="http://tizen.org/metadata/action/provider" value="{a["name"]}"/>'
            )
        lines.append("    </ui-application>")
        lines.append("")

    if spec.has_svc:
        lines.append(
            f'    <service-application appid="{spec.pkgid}.service" exec="dali-{spec.slug}-service" type="capp" multiple="false" taskmanage="false" auto-restart="false" on-boot="false">'
        )
        lines.append(f"        <label>{spec.label} Background Service</label>")
        lines.append(
            '        <metadata key="http://tizen.org/metadata/action/allow-background-launch" value="true"/>'
        )
        if not spec.has_ui:
            for p in plugin_actions:
                lines.append(
                    f'        <metadata key="http://tizen.org/metadata/action" value="{p["_file"].name}"/>'
                )
        for a in bg_actions:
            lines.append(
                f'        <metadata key="http://tizen.org/metadata/action/provider" value="{a["name"]}"/>'
            )
        lines.append("    </service-application>")
        lines.append("")

    lines.append("    <privileges>")
    for pr in privs:
        lines.append(f"        <privilege>{pr}</privilege>")
    lines.append("    </privileges>")
    lines.append("</manifest>")
    return "\n".join(lines) + "\n"


def render_manifest_rpk(
    spec: PkgSpec,
    plugin_actions: list[dict],
    privs: list[str],
) -> str:
    lines = [
        '<?xml version="1.0" encoding="utf-8"?>',
        f'<manifest xmlns="http://tizen.org/ns/packages" api-version="10.0" package="{spec.pkgid}" version="0.1.0" type="rpk" res-type="org.tizen.action.plugin.{spec.slug}" res-version="1.0.0">',
        f"    <label>{spec.label}</label>",
    ]
    for p in plugin_actions:
        lines.append(
            f'    <metadata key="http://tizen.org/metadata/action" value="{p["_file"].name}"/>'
        )
    if privs:
        lines.append("    <privileges>")
        for pr in privs:
            lines.append(f"        <privilege>{pr}</privilege>")
        lines.append("    </privileges>")
    lines.append("</manifest>")
    return "\n".join(lines) + "\n"


def so_base_name(filename: str) -> str:
    base = filename
    if base.startswith("lib"):
        base = base[3:]
    if base.endswith(".so"):
        base = base[:-3]
    return base


def scaffold_tpk(spec: PkgSpec, seq: dict[str, list[str]]) -> dict[str, Any]:
    app_dir = REPO_ROOT / "apps" / spec.slug
    if app_dir.exists():
        shutil.rmtree(app_dir)
    for sub in ("gen", "res", "src/model", "src/provider"):
        (app_dir / sub).mkdir(parents=True, exist_ok=True)
    if spec.has_ui:
        (app_dir / "src/ui").mkdir(parents=True, exist_ok=True)
    if spec.has_svc:
        (app_dir / "src/service").mkdir(parents=True, exist_ok=True)

    ns_name = f"{spec.slug}_domain"
    fg_actions: list[dict] = []
    bg_actions: list[dict] = []
    if spec.tidl_category:
        fg_actions, bg_actions = load_tidl_actions(spec.tidl_category, seq)
    plugin_actions = load_plugin_actions(spec.plugin_categories)

    # Copy bundled plugin/appControl .action files into res/.
    for p in plugin_actions:
        shutil.copy2(p["_file"], app_dir / "res" / p["_file"].name)

    # Collect plugin .so names (type == "plugin" only).
    so_files = sorted(
        {
            p["details"]["pluginPath"]
            for p in plugin_actions
            if p.get("type") == "plugin" and p.get("details", {}).get("pluginPath")
        }
    )
    has_plugins = bool(so_files)
    if has_plugins:
        (app_dir / "src/plugin").mkdir(parents=True, exist_ok=True)

    # Codegen ImplView (for UI apps) and Impl<Cat> (for TIDL categories).
    cat_short = spec.tidl_category.split(".")[-1] if spec.tidl_category else None
    gen_ns = stub_cls = None
    methods: list[tuple[str, str, str]] = []
    if spec.has_ui:
        run_codegen("Tizen.Action.View", app_dir / "gen" / "ImplView")
        (app_dir / "src/provider" / f"{spec.slug}_view_provider.h").write_text(
            render_view_provider_h(spec, ns_name), encoding="utf-8"
        )
    if spec.tidl_category and cat_short:
        run_codegen(spec.tidl_category, app_dir / "gen" / f"Impl{cat_short}")
        gen_ns, stub_cls, methods = parse_generated_methods(
            app_dir / "gen" / f"Impl{cat_short}.h"
        )

    # Write model.
    (app_dir / "src/model" / f"{spec.slug}_model.h").write_text(
        render_model_h(spec.slug, ns_name, spec.label), encoding="utf-8"
    )
    (app_dir / "src/model" / f"{spec.slug}_model.cc").write_text(
        render_model_cc(spec.slug, ns_name, spec.label), encoding="utf-8"
    )

    # Write FG/BG providers.
    fg_method_names = {a["name"].split("_", 1)[1] for a in fg_actions}
    bg_method_names = {a["name"].split("_", 1)[1] for a in bg_actions}
    if spec.has_ui and spec.tidl_category and gen_ns and stub_cls:
        (app_dir / "src/provider" / f"{spec.slug}_fg_provider.h").write_text(
            render_provider_h(
                spec,
                ns_name,
                "fg",
                f"Impl{cat_short}.h",
                gen_ns,
                stub_cls,
                methods,
                fg_method_names,
                f"{spec.pkgid}.service",
            ),
            encoding="utf-8",
        )
    if spec.has_svc and spec.tidl_category and gen_ns and stub_cls:
        (app_dir / "src/provider" / f"{spec.slug}_bg_provider.h").write_text(
            render_provider_h(
                spec,
                ns_name,
                "bg",
                f"Impl{cat_short}.h",
                gen_ns,
                stub_cls,
                methods,
                bg_method_names,
                spec.pkgid,
            ),
            encoding="utf-8",
        )

    # Write UI main.
    if spec.has_ui:
        (app_dir / "src/ui" / "main.cc").write_text(
            render_ui_main(
                spec, ns_name, fg_actions, bg_actions, plugin_actions, stub_cls, gen_ns
            ),
            encoding="utf-8",
        )

    # Write Service main + plugin handler + .so shims.
    plugin_targets = []
    if has_plugins:
        (app_dir / "src/plugin" / f"{spec.slug}_plugin_handler.h").write_text(
            render_plugin_handler_h(spec, ns_name), encoding="utf-8"
        )
        (app_dir / "src/plugin" / f"{spec.slug}_plugin_handler.cc").write_text(
            render_plugin_handler_cc(spec, ns_name, plugin_actions), encoding="utf-8"
        )
        for i, so_name in enumerate(so_files):
            shim = app_dir / "src/plugin" / f"plugin_{i}.cc"
            shim.write_text(
                render_tpk_plugin_shim(f"{spec.pkgid}.service"), encoding="utf-8"
            )
            plugin_targets.append(
                (
                    f"{spec.slug}-plugin-{i}",
                    so_base_name(so_name),
                    shim.relative_to(app_dir).as_posix(),
                    so_name,
                )
            )

    if spec.has_svc and gen_ns and stub_cls:
        (app_dir / "src/service" / "main.cc").write_text(
            render_service_main(spec, ns_name, gen_ns, stub_cls, has_plugins),
            encoding="utf-8",
        )

    # Privileges & profile.
    privs = {
        "http://tizen.org/privilege/datasharing",
        "http://tizen.org/privilege/appmanager.launch",
    }
    pprivs: set[str] = set()
    for a in [*fg_actions, *bg_actions, *plugin_actions]:
        for rp in a.get("requiredPrivileges", []):
            if "/internal/default/" in rp:
                continue
            privs.add(rp)
        if a.get("providerPrivilegeLevel"):
            pprivs.add(a["providerPrivilegeLevel"])
    priv_list = sorted(privs)
    profile = detect_profile(spec, privs, pprivs)

    (app_dir / "tizen-manifest.xml.in").write_text(
        render_manifest_tpk(spec, fg_actions, bg_actions, plugin_actions, priv_list),
        encoding="utf-8",
    )

    # CMakeLists.txt
    cmake_lines = [
        "cmake_minimum_required(VERSION 3.16)",
        "",
        f"add_library({spec.slug}-domain STATIC src/model/{spec.slug}_model.cc)",
        f"target_include_directories({spec.slug}-domain PUBLIC ${{CMAKE_CURRENT_SOURCE_DIR}}/src)",
        f"target_compile_features({spec.slug}-domain PUBLIC cxx_std_17)",
        f"target_compile_options({spec.slug}-domain PRIVATE -Wall -Wextra -Werror)",
        f"target_link_libraries({spec.slug}-domain PUBLIC action-common)",
        "",
        "if(BUILD_TIZEN_APPS)",
        "  find_package(PkgConfig REQUIRED)",
        "  pkg_check_modules(RPC_PORT REQUIRED IMPORTED_TARGET rpc-port)",
        "  pkg_check_modules(BUNDLE REQUIRED IMPORTED_TARGET bundle)",
        "  pkg_check_modules(GLIB2 REQUIRED IMPORTED_TARGET glib-2.0)",
        "  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)",
        "  pkg_check_modules(APP_CONTROL REQUIRED IMPORTED_TARGET capi-appfw-app-control)",
        "  pkg_check_modules(APP_COMMON REQUIRED IMPORTED_TARGET capi-appfw-app-common)",
    ]
    if spec.has_ui:
        cmake_lines += [
            f"  add_library({spec.slug}-gen-view STATIC gen/ImplView.cc)",
            f"  target_include_directories({spec.slug}-gen-view PUBLIC ${{CMAKE_CURRENT_SOURCE_DIR}}/gen)",
            f"  target_compile_features({spec.slug}-gen-view PUBLIC cxx_std_17)",
            f"  target_link_libraries({spec.slug}-gen-view PUBLIC PkgConfig::RPC_PORT PkgConfig::BUNDLE PkgConfig::GLIB2 PkgConfig::DLOG PkgConfig::APP_COMMON dl)",
        ]
    if spec.tidl_category and cat_short:
        cmake_lines += [
            f"  add_library({spec.slug}-gen-tidl STATIC gen/Impl{cat_short}.cc)",
            f"  target_include_directories({spec.slug}-gen-tidl PUBLIC ${{CMAKE_CURRENT_SOURCE_DIR}}/gen)",
            f"  target_compile_features({spec.slug}-gen-tidl PUBLIC cxx_std_17)",
            f"  target_link_libraries({spec.slug}-gen-tidl PUBLIC PkgConfig::RPC_PORT PkgConfig::BUNDLE PkgConfig::GLIB2 PkgConfig::DLOG PkgConfig::APP_COMMON dl)",
        ]
    bins = []
    if spec.has_ui:
        bname = f"dali-{spec.slug}-ui"
        bins.append(bname)
        tidl_lib = f"{spec.slug}-gen-tidl" if spec.tidl_category else ""
        cmake_lines += [
            f"  add_executable({bname} src/ui/main.cc)",
            f"  target_compile_options({bname} PRIVATE -Wall -Wextra -Werror)",
            f"  target_link_libraries({bname} PRIVATE {spec.slug}-domain action-common oneui-dali {spec.slug}-gen-view {tidl_lib} PkgConfig::APP_CONTROL PkgConfig::DLOG)",
        ]
    if spec.has_svc and spec.tidl_category:
        bname = f"dali-{spec.slug}-service"
        bins.append(bname)
        extra_src = f"src/plugin/{spec.slug}_plugin_handler.cc" if has_plugins else ""
        cmake_lines += [
            f"  add_executable({bname} src/service/main.cc {extra_src})",
            f"  target_compile_options({bname} PRIVATE -Wall -Wextra -Werror)",
            f"  target_link_libraries({bname} PRIVATE {spec.slug}-domain service-common plugin-common action-common {spec.slug}-gen-tidl PkgConfig::DLOG)",
        ]
    libs = []
    for tgt, out_name, src_rel, so_name in plugin_targets:
        libs.append(so_name)
        cmake_lines += [
            f"  add_library({tgt} SHARED {src_rel})",
            f'  set_target_properties({tgt} PROPERTIES OUTPUT_NAME "{out_name}" PREFIX "lib" C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)',
            f"  target_compile_options({tgt} PRIVATE -Wall -Wextra -Werror)",
            f"  target_link_libraries({tgt} PRIVATE plugin-common action-common)",
        ]
    cmake_lines += [
        "  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/tizen-manifest.xml.in ${CMAKE_CURRENT_BINARY_DIR}/tizen-manifest.xml COPYONLY)",
        "endif()",
        "",
    ]
    (app_dir / "CMakeLists.txt").write_text("\n".join(cmake_lines), encoding="utf-8")

    return {
        "slug": spec.slug,
        "pkgid": spec.pkgid,
        "kind": "tpk",
        "dir": f"apps/{spec.slug}",
        "profile": f"action-provider-test-{profile}",
        "bins": bins,
        "libs": libs,
        "has_res": bool(plugin_actions),
        "counts": {
            "fg": len(fg_actions),
            "bg": len(bg_actions),
            "view": len(COMMON_VIEW_ACTIONS) if spec.has_ui else 0,
            "plugin": sum(1 for p in plugin_actions if p.get("type") == "plugin"),
            "app_control": sum(
                1 for p in plugin_actions if p.get("type") == "appControl"
            ),
        },
        "actions": {
            "fg": [a["name"] for a in fg_actions],
            "bg": [a["name"] for a in bg_actions],
            "plugin": [p["name"] for p in plugin_actions],
        },
    }


def scaffold_rpk(spec: PkgSpec) -> dict[str, Any]:
    rpk_dir = REPO_ROOT / "plugins" / spec.slug
    if rpk_dir.exists():
        shutil.rmtree(rpk_dir)
    (rpk_dir / "res").mkdir(parents=True, exist_ok=True)
    (rpk_dir / "src/plugin").mkdir(parents=True, exist_ok=True)

    plugin_actions = load_plugin_actions(spec.plugin_categories)
    for p in plugin_actions:
        shutil.copy2(p["_file"], rpk_dir / "res" / p["_file"].name)

    so_files = sorted(
        {
            p["details"]["pluginPath"]
            for p in plugin_actions
            if p.get("type") == "plugin" and p.get("details", {}).get("pluginPath")
        }
    )
    assert len(so_files) == 1, f"Expected 1 .so for RPK {spec.slug}, got {so_files}"
    so_name = so_files[0]

    (rpk_dir / "src/plugin" / f"{spec.slug}_plugin.cc").write_text(
        render_rpk_plugin_impl(spec, plugin_actions), encoding="utf-8"
    )

    privs: set[str] = set()
    for p in plugin_actions:
        for rp in p.get("requiredPrivileges", []):
            privs.add(rp)
    profile = detect_profile(spec, privs, set())

    (rpk_dir / "tizen-manifest.xml.in").write_text(
        render_manifest_rpk(spec, plugin_actions, sorted(privs)), encoding="utf-8"
    )

    tgt = f"rpk-{spec.slug}-plugin"
    out_name = so_base_name(so_name)
    cmake = "\n".join(
        [
            "cmake_minimum_required(VERSION 3.16)",
            "",
            "if(BUILD_TIZEN_APPS)",
            f"  add_library({tgt} SHARED src/plugin/{spec.slug}_plugin.cc)",
            f'  set_target_properties({tgt} PROPERTIES OUTPUT_NAME "{out_name}" PREFIX "lib" C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)',
            f"  target_compile_options({tgt} PRIVATE -Wall -Wextra -Werror)",
            f"  target_link_libraries({tgt} PRIVATE plugin-common action-common)",
            "  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/tizen-manifest.xml.in ${CMAKE_CURRENT_BINARY_DIR}/tizen-manifest.xml COPYONLY)",
            "endif()",
            "",
        ]
    )
    (rpk_dir / "CMakeLists.txt").write_text(cmake, encoding="utf-8")

    return {
        "slug": spec.slug,
        "pkgid": spec.pkgid,
        "kind": "rpk",
        "dir": f"plugins/{spec.slug}",
        "profile": f"action-provider-test-{profile}",
        "bins": [],
        "libs": [so_name],
        "has_res": True,
        "counts": {
            "fg": 0,
            "bg": 0,
            "view": 0,
            "plugin": len(plugin_actions),
            "app_control": 0,
        },
        "actions": {
            "fg": [],
            "bg": [],
            "plugin": [p["name"] for p in plugin_actions],
        },
    }


def write_root_cmake() -> None:
    app_lines = ["  add_subdirectory(apps/settings)"]
    for s in SPECS:
        if s.kind == "tpk":
            app_lines.append(f"  add_subdirectory(apps/{s.slug})")
    rpk_lines = [
        f"  add_subdirectory(plugins/{s.slug})" for s in SPECS if s.kind == "rpk"
    ]

    content = "\n".join(
        [
            "cmake_minimum_required(VERSION 3.16)",
            "project(dali-action-provider LANGUAGES C CXX)",
            "",
            "set(CMAKE_CXX_STANDARD 17)",
            "set(CMAKE_CXX_STANDARD_REQUIRED ON)",
            "set(CMAKE_POSITION_INDEPENDENT_CODE ON)",
            "",
            'option(BUILD_TESTING "Build GTest unit tests" OFF)',
            'option(BUILD_TIZEN_APPS "Build Tizen UI/Service/Plugin targets" ON)',
            "",
            "if(BUILD_TESTING)",
            "  enable_testing()",
            "  find_package(PkgConfig REQUIRED)",
            "  pkg_check_modules(GTEST REQUIRED IMPORTED_TARGET gtest)",
            "  pkg_check_modules(GTEST_MAIN REQUIRED IMPORTED_TARGET gtest_main)",
            "  if(NOT TARGET GTest::gtest_main)",
            "    add_library(GTest::gtest_main ALIAS PkgConfig::GTEST_MAIN)",
            "  endif()",
            "endif()",
            "",
            "include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ActionCodegen.cmake)",
            "",
            "add_subdirectory(shared/oneui-dali)",
            "add_subdirectory(shared/action-common)",
            "add_subdirectory(shared/service-common)",
            "add_subdirectory(shared/plugin-common)",
            "",
            "if(BUILD_TIZEN_APPS OR BUILD_TESTING)",
            *app_lines,
            *rpk_lines,
            "endif()",
            "",
        ]
    )
    (REPO_ROOT / "CMakeLists.txt").write_text(content, encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--plan-out",
        type=Path,
        default=SCRATCH_DIR / "packages_plan.json",
    )
    parser.add_argument(
        "--overwrite-packages",
        action="store_true",
        help="Really replace the packages below apps/ and plugins/",
    )
    args = parser.parse_args()
    if not args.overwrite_packages:
        parser.error(
            "deprecated: this overwrites apps/, plugins/ and CMakeLists.txt "
            "with the Wave 1 pattern (see --overwrite-packages)"
        )

    seq = load_action_seq()
    plan: list[dict[str, Any]] = [
        {
            "slug": "settings",
            "pkgid": "org.tizen.settings",
            "kind": "tpk",
            "dir": "apps/settings",
            "profile": "action-provider-test-platform",
            "bins": ["dali-settings-ui", "dali-settings-service"],
            "libs": [
                "libsettings-plugin-actions.so",
                "libaction-settings-bluetooth-speaker.so",
                "libnetworkspeaker-plugin-actions.so",
                "libaction-magnification-get-zoom.so",
            ],
            "has_res": True,
            "counts": {"fg": 2, "bg": 6, "view": 3, "plugin": 13, "app_control": 1},
        }
    ]

    for spec in SPECS:
        entry = scaffold_tpk(spec, seq) if spec.kind == "tpk" else scaffold_rpk(spec)
        plan.append(entry)
        c = entry["counts"]
        print(
            f"Scaffolded {entry['kind'].upper():3s} {entry['pkgid']:35s} "
            f"FG={c['fg']:2d} BG={c['bg']:2d} V={c['view']} P={c['plugin']:2d} A={c['app_control']} "
            f"profile={entry['profile']}"
        )

    write_root_cmake()
    args.plan_out.parent.mkdir(parents=True, exist_ok=True)
    args.plan_out.write_text(json.dumps(plan, indent=2), encoding="utf-8")

    tot = {
        k: sum(e["counts"][k] for e in plan)
        for k in ("fg", "bg", "view", "plugin", "app_control")
    }
    print(
        f"\nTOTAL ({len(plan)} packages): FG={tot['fg']} BG={tot['bg']} TIDL={tot['fg'] + tot['bg']} View={tot['view']} Plugin={tot['plugin']} AppControl={tot['app_control']}"
    )
    print(f"Wrote plan: {args.plan_out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
