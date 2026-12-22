# Plugin: App (독립 RPK) (`org.tizen.plugin.app`)

설치된 앱 조회·실행·종료(시스템 데몬 보호 가드 포함)와 스토어 앱 검색·설치 플러그인 11종을 제공하는 독립 RPK입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.plugin.app` |
| **Wave / 포맷** | W5 · RPK |
| **구성 / 테마** | 독립 Plugin (RPK) · Plugin RPK (UI 없음) |
| **UI 앱 ID** | — |
| **Service 앱 ID** | — |
| **액션 수량** | FG TIDL `0` · BG TIDL `0` · Plugin `11` · AppControl `0` · `Common_View` `0` |
| **소스 경로** | `plugins/app/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.plugin.app.rpk` · `packages/armv7l/org.tizen.plugin.app.rpk` |

## 2. 실행 구조 (Headless)

이 패키지는 별도의 DALi UI 창을 띄우지 않는 백그라운드/플러그인 전용 구성입니다. `tizen-action` 프레임워크(`amd`) 또는 `tizen-action-plugin-launcher`에서 요청을 직접 처리합니다.

## 3. 제공 액션 목록

### Plugin 액션 (11건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.App_FindStoreApps` | `—` | `libplugin-action-tv-app.so` | `query`, `limit` | Find apps in the TV Apps Store by name, whether or not they are installed; searches installable apps, not wat… |
| `Tv_Tizen.Action.Plugin.App_Get` | `—` | `libplugin-action-tv-app.so` | `app` | Get one installed app's version, running state, whether it is removable or PIN-locked, preload, install sourc… |
| `Tv_Tizen.Action.Plugin.App_GetForeground` | `—` | `libplugin-action-tv-app.so` | — | Get the single app that currently has window input focus (app_id, display label, and pid) for live screen ins… |
| `Tv_Tizen.Action.Plugin.App_Install` | `—` | `libplugin-action-tv-app.so` | `store_id` | Install an app from the TV Apps Store by its store id |
| `Tv_Tizen.Action.Plugin.App_Launch` | `—` | `libplugin-action-tv-app.so` | `app` | Launch or resume an app by display name or id and confirm it is on screen. Use Content_Play to play a specifi… |
| `Tv_Tizen.Action.Plugin.App_LaunchMyContentsUsb` | `—` | `libplugin-action-tv-app.so` | `devicePath` | Open USB storage in MyContents file browser. If devicePath is omitted, the primary USB device is resolved aut… |
| `Tv_Tizen.Action.Plugin.App_LaunchStoreDetail` | `—` | `libplugin-action-tv-app.so` | `storeId` | Open Apps detail |
| `Tv_Tizen.Action.Plugin.App_LaunchStoreSettings` | `—` | `libplugin-action-tv-app.so` | `storeId` | Open Apps settings |
| `Tv_Tizen.Action.Plugin.App_List` | `—` | `libplugin-action-tv-app.so` | `query`, `type`, `include_hidden`, `limit` | List installed apps, optionally only those matching a name; lists installed apps, not TV channels or watchabl… |
| `Tv_Tizen.Action.Plugin.App_ListRunning` | `—` | `libplugin-action-tv-app.so` | `include_service` | List every running app, foreground and background |
| `Tv_Tizen.Action.Plugin.App_Terminate` | `—` | `libplugin-action-tv-app.so` | `app` | Stop an app by display name or id and confirm it stopped |

## 4. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.plugin.app.rpk

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.App_FindStoreApps\", \"arguments\": {\"query\": \"<value>\"}}}'"
```

## 5. 단위 테스트

- `plugins/app/tests/app_plugin_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
