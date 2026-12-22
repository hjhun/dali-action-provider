# Profile (`org.tizen.profile`)

활성 프로필 히어로 카드, Family/Kids/Guest 전환 및 화면 라우팅을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.profile` |
| **Wave / 포맷** | W5 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.profile` |
| **Service 앱 ID** | `org.tizen.profile.service` |
| **액션 수량** | FG TIDL `1` · BG TIDL `3` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/profile/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.profile.tpk` · `packages/armv7l/org.tizen.profile.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (활성 프로필) | 세부 화면 — 프로필 관리 탭 (`Tab: Manage`) |
| :---: | :---: |
| ![기본 화면 (활성 프로필)](images/profile.png) | ![세부 화면 — 프로필 관리 탭 (`Tab: Manage`)](images/profile_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (1건)

- `Tv_Tizen.Action.Profile_GoToScreen`

### BG TIDL (3건)

- `Tv_Tizen.Action.Profile_GetCurrentProfile`
- `Tv_Tizen.Action.Profile_GetProfiles`
- `Tv_Tizen.Action.Profile_SwitchProfile`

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
sdb -s <serial> install packages/x86_64/org.tizen.profile.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.profile"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.Profile_GetCurrentProfile"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.profile\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/profile/tests/profile_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
