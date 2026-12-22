# Context (Service 전용) (`org.tizen.context`)

ContextEngine 카탈로그·이력·민감 컨텍스트·날씨 서비스를 백그라운드 TIDL과 4개 플러그인으로 제공하는 Service 전용 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.context` |
| **Wave / 포맷** | W5 · TPK |
| **구성 / 테마** | Service 전용 (TPK) · Service 전용 (UI 없음) |
| **UI 앱 ID** | — |
| **Service 앱 ID** | `org.tizen.context.service` |
| **액션 수량** | FG TIDL `0` · BG TIDL `4` · Plugin `4` · AppControl `0` · `Common_View` `0` |
| **소스 경로** | `apps/context/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.context.tpk` · `packages/armv7l/org.tizen.context.tpk` |

## 2. 실행 구조 (Headless)

이 패키지는 별도의 DALi UI 창을 띄우지 않는 백그라운드/플러그인 전용 구성입니다. `tizen-action` 프레임워크(`amd`) 또는 `tizen-action-plugin-launcher`에서 요청을 직접 처리합니다.

## 3. 제공 액션 목록

### BG TIDL (4건)

- `Tv_Tizen.Action.Context_GetCatalog`
- `Tv_Tizen.Action.Context_GetData`
- `Tv_Tizen.Action.Context_GetSensitiveContext`
- `Tv_Tizen.Action.Context_GetWeatherForecast`

### Plugin 액션 (4건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Context_GetCatalog` | `—` | `libplugin-action-tv-context.so` | `plugins` | List ContextEngine plugins and keys available on this TV. Without plugins, returns a summary (plugin names an… |
| `Tv_Tizen.Action.Plugin.Context_GetContext` | `—` | `libplugin-action-tv-context.so` | `plugin`, `key`, `guid`, `puid` | Read the current value of one ContextEngine key |
| `Tv_Tizen.Action.Plugin.Context_GetContextByCount` | `—` | `libplugin-action-tv-context.so` | `plugin`, `key`, `count`, `guid` … | Read the newest N records of a ContextEngine history key |
| `Tv_Tizen.Action.Plugin.Context_GetContextByTimestamp` | `—` | `libplugin-action-tv-context.so` | `plugin`, `key`, `start_time`, `end_time` … | Read ContextEngine history between device-local dates or times |

## 4. 선언된 Tizen 권한

- `http://tizen.org/privilege/appmanager.launch`
- `http://tizen.org/privilege/datasharing`

## 5. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.context.tpk

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Context_GetCatalog\", \"arguments\": {\"plugins\": \"<value>\"}}}'"
```

## 6. 단위 테스트

- `apps/context/tests/context_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
