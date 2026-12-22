# IoT (SmartThings) (`org.tizen.iot`)

SmartThings 위치/방 사이드바, 씬(Scene) 실행 및 6종 스마트 기기 제어를 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.iot` |
| **Wave / 포맷** | W4 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.iot` |
| **Service 앱 ID** | `org.tizen.iot.service` |
| **액션 수량** | FG TIDL `5` · BG TIDL `10` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/iot/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.iot.tpk` · `packages/armv7l/org.tizen.iot.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (SmartThings 홈) | 세부 화면 — Good Morning 씬 실행 후 (`Scene: Good Morning`) |
| :---: | :---: |
| ![기본 화면 (SmartThings 홈)](images/iot.png) | ![세부 화면 — Good Morning 씬 실행 후 (`Scene: Good Morning`)](images/iot_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (5건)

- `Tv_Tizen.Action.IoT_ShowCamera`
- `Tv_Tizen.Action.IoT_ShowDevices`
- `Tv_Tizen.Action.IoT_ShowFavorites`
- `Tv_Tizen.Action.IoT_ShowMapView`
- `Tv_Tizen.Action.IoT_ShowRoutines`

### BG TIDL (10건)

- `Tv_Tizen.Action.IoT_ControlDevice`
- `Tv_Tizen.Action.IoT_GetDeviceCapabilityStatuses`
- `Tv_Tizen.Action.IoT_GetDevices`
- `Tv_Tizen.Action.IoT_GetLocations`
- `Tv_Tizen.Action.IoT_GetRooms`
- `Tv_Tizen.Action.IoT_GetScenes`
- `Tv_Tizen.Action.IoT_GetSelfDevices`
- `Tv_Tizen.Action.IoT_GetSelfLocation`
- `Tv_Tizen.Action.IoT_GetSupportedCommands`
- `Tv_Tizen.Action.IoT_RunScene`

### `Common_View` (3건)

UI 트리의 주석(`AnnotatedView`)과 포커스 상태를 조회하는 공통 액션입니다.

- `Common_Tizen.Action.View_FindById`
- `Common_Tizen.Action.View_GetAnnotatedViews`
- `Common_Tizen.Action.View_GetFocusedView`

## 4. 선언된 Tizen 권한

- `http://tizen.org/privilege/appmanager.launch`
- `http://tizen.org/privilege/datasharing`

## 5. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.iot.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.iot"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.IoT_ControlDevice"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.iot\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/iot/tests/iot_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
