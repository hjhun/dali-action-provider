# SecurityCenter (`org.tizen.securitycenter`)

Samsung Knox 보안 상태, 카메라/마이크 권한 변경, EDP/백서/버그바운티 화면을 AppControl로 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.securitycenter` |
| **Wave / 포맷** | W5 · TPK |
| **구성 / 테마** | UI 전용 (TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.securitycenter` |
| **Service 앱 ID** | — |
| **액션 수량** | FG TIDL `0` · BG TIDL `0` · Plugin `0` · AppControl `6` · `Common_View` `3` |
| **소스 경로** | `apps/securitycenter/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.securitycenter.tpk` · `packages/armv7l/org.tizen.securitycenter.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (Knox 보안 상태) | 세부 화면 — EDP 상세 탭 (`Tab: EDP`) |
| :---: | :---: |
| ![기본 화면 (Knox 보안 상태)](images/securitycenter.png) | ![세부 화면 — EDP 상세 탭 (`Tab: EDP`)](images/securitycenter_detail.png) |

## 3. 제공 액션 목록

### AppControl 액션 (6건)

| 액션 이름 | `operation` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- |
| `App_SecurityCenter.Action.Security_ChangeCameraPermission` | `—` | `AppName` | Opens the Security Center camera permission screen so the user can allow or deny camera access for apps. If a… |
| `App_SecurityCenter.Action.Security_ChangeMicrophonePermission` | `—` | `AppName` | Opens the Security Center microphone permission screen so the user can allow or deny microphone access for ap… |
| `App_SecurityCenter.Action.Security_ShowBugBounty` | `—` | — | Opens the Samsung TV security bug bounty and vulnerability reporting page in the browser, where security issu… |
| `App_SecurityCenter.Action.Security_ShowEDP` | `—` | — | Opens Enhanced Device Protection (EDP), the Knox Matrix device protection app for Samsung TV. If the app is n… |
| `App_SecurityCenter.Action.Security_ShowSecurityStatusOfDevices` | `—` | — | Opens the Security status of your devices dashboard, which shows the security status of the Samsung devices l… |
| `App_SecurityCenter.Action.Security_ShowWhitepaper` | `—` | — | Opens the Samsung TV security whitepaper in Security Center, which explains how the TV protects the device an… |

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
sdb -s <serial> install packages/x86_64/org.tizen.securitycenter.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.securitycenter"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"App_SecurityCenter.Action.Security_ChangeCameraPermission\", \"arguments\": {\"AppName\": \"<value>\"}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.securitycenter\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/securitycenter/tests/securitycenter_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
