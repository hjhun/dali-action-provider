# Plugin: Control (독립 RPK) (`org.tizen.plugin.control`)

안전 시뮬레이션 전용 TV 전원 제어(`PowerOn`/`PowerOff`) 플러그인 2종을 제공하는 독립 RPK입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.plugin.control` |
| **Wave / 포맷** | W5 · RPK |
| **구성 / 테마** | 독립 Plugin (RPK) · Plugin RPK (UI 없음) |
| **UI 앱 ID** | — |
| **Service 앱 ID** | — |
| **액션 수량** | FG TIDL `0` · BG TIDL `0` · Plugin `2` · AppControl `0` · `Common_View` `0` |
| **소스 경로** | `plugins/control/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.plugin.control.rpk` · `packages/armv7l/org.tizen.plugin.control.rpk` |

## 2. 실행 구조 (Headless)

이 패키지는 별도의 DALi UI 창을 띄우지 않는 백그라운드/플러그인 전용 구성입니다. `tizen-action` 프레임워크(`amd`) 또는 `tizen-action-plugin-launcher`에서 요청을 직접 처리합니다.

## 3. 제공 액션 목록

### Plugin 액션 (2건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Control_PowerOff` | `—` | `libplugin-action-tv-control.so` | — | Turn off the TV |
| `Tv_Tizen.Action.Plugin.Control_PowerOn` | `—` | `libplugin-action-tv-control.so` | — | Turn on the TV |

## 4. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.plugin.control.rpk

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Control_PowerOff\", \"arguments\": {}}}'"
```

## 5. 단위 테스트

- `plugins/control/tests/control_plugin_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
