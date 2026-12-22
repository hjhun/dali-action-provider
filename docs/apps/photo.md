# Photo (`org.tizen.photo`)

갤러리 앨범/사진 그리드, 슬라이드쇼, Art Mode 연동 및 휴대폰 Storage Share 플러그인을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.photo` |
| **Wave / 포맷** | W2 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.photo` |
| **Service 앱 ID** | `org.tizen.photo.service` |
| **액션 수량** | FG TIDL `8` · BG TIDL `4` · Plugin `2` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/photo/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.photo.tpk` · `packages/armv7l/org.tizen.photo.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (사진 그리드) | 세부 화면 — 앨범 목록 탭 (`Tab: Albums`) |
| :---: | :---: |
| ![기본 화면 (사진 그리드)](images/photo.png) | ![세부 화면 — 앨범 목록 탭 (`Tab: Albums`)](images/photo_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (8건)

- `Tv_Tizen.Action.Photo_GetCurrent`
- `Tv_Tizen.Action.Photo_Open`
- `Tv_Tizen.Action.Photo_OpenInGenerativePhoto`
- `Tv_Tizen.Action.Photo_PlayMemory`
- `Tv_Tizen.Action.Photo_Show`
- `Tv_Tizen.Action.Photo_ShowInArtMode`
- `Tv_Tizen.Action.Photo_StartSlideshow`
- `Tv_Tizen.Action.Photo_StopSlideshow`

### BG TIDL (4건)

- `Tv_Tizen.Action.Photo_AddPhoto`
- `Tv_Tizen.Action.Photo_DeletePhoto`
- `Tv_Tizen.Action.Photo_GetMemories`
- `Tv_Tizen.Action.Photo_Search`

### Plugin 액션 (2건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices` | `read` | `libaction-storageshare.so` | — | List phones paired via Storage Share with name, MAC and connection state; use it to get device_name or device… |
| `Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage` | `execute` | `libaction-storageshare.so` | `device_name`, `device_mac`, `user_query` | Connect a phone or tablet paired via Storage Share (wireless pairing, not USB) and open its stored photos on… |

### `Common_View` (3건)

UI 트리의 주석(`AnnotatedView`)과 포커스 상태를 조회하는 공통 액션입니다.

- `Common_Tizen.Action.View_FindById`
- `Common_Tizen.Action.View_GetAnnotatedViews`
- `Common_Tizen.Action.View_GetFocusedView`

### 연관 Composite Action

이 앱의 액션은 [Composite Actions 샘플 가이드](../composite-actions-guide.md)의 다음 계획에서 자식으로 사용됩니다:

- `Tv_Tizen.Action.Composite_OpenNamedPhonePhotos` — 조회 → `select(casefold)` → Storage Share 연결

## 4. 선언된 Tizen 권한

- `http://tizen.org/privilege/appmanager.launch`
- `http://tizen.org/privilege/datasharing`

## 5. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.photo.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.photo"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices\", \"arguments\": {}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.photo\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/photo/tests/photo_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
