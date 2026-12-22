# Reminder (`org.tizen.reminder`)

할 일과 미리 알림 목록의 생성·검색·수정·삭제를 담당하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.reminder` |
| **Wave / 포맷** | W2 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.reminder` |
| **Service 앱 ID** | `org.tizen.reminder.service` |
| **액션 수량** | FG TIDL `0` · BG TIDL `4` · Plugin `0` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/reminder/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.reminder.tpk` · `packages/armv7l/org.tizen.reminder.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (전체 미리 알림) | 세부 화면 — 오늘 할 일 필터 (`Nav: Today (2)`) |
| :---: | :---: |
| ![기본 화면 (전체 미리 알림)](images/reminder.png) | ![세부 화면 — 오늘 할 일 필터 (`Nav: Today (2)`)](images/reminder_detail.png) |

## 3. 제공 액션 목록

### BG TIDL (4건)

- `Tv_Tizen.Action.Reminder_Add`
- `Tv_Tizen.Action.Reminder_Delete`
- `Tv_Tizen.Action.Reminder_Search`
- `Tv_Tizen.Action.Reminder_Update`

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
sdb -s <serial> install packages/x86_64/org.tizen.reminder.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.reminder"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool get-action --json Tv_Tizen.Action.Reminder_Add"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.reminder\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/reminder/tests/reminder_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
