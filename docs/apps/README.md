# 앱별 가이드 및 스크린샷 (25개 패키지)

`dali-action-provider` 스위트에 포함된 **21개 One UI DALi 앱**, **1개 Service 전용 앱(`context`)**, **3개 독립 Plugin RPK**의 개별 가이드 페이지입니다. 각 페이지에서 `winfo -dump_screen`으로 캡처한 **기본 화면 + 세부 화면 스크린샷**(총 42장), 제공 액션 목록(TIDL/Plugin/AppControl/`Common_View`), 선언 권한 및 `action-tool` 실행 예시를 확인할 수 있습니다.

> 복합 Action 샘플은 [Composite Actions 가이드](../composite-actions-guide.md), 전체 요약 카탈로그는 [apps-catalog.md](../apps-catalog.md)를 참고하세요.

---

| Wave | 가이드 페이지 | 패키지 ID | 구성 | TIDL (FG/BG) | Plugin | AppCtrl | `Common_View` | 미리보기 |
| :---: | :--- | :--- | :--- | :---: | :---: | :---: | :---: | :---: |
| W2 | [Calendar](calendar.md) | `org.tizen.calendar` | UI + Service (Dual TPK) | 0/4 | 0 | 0 | 3 | ![Calendar](images/calendar.png) |
| W2 | [Health](health.md) | `org.tizen.health` | UI + Service (Dual TPK) | 2/1 | 0 | 0 | 3 | ![Health](images/health.png) |
| W2 | [Photo](photo.md) | `org.tizen.photo` | UI + Service (Dual TPK) | 8/4 | 2 | 0 | 3 | ![Photo](images/photo.png) |
| W2 | [Reminder](reminder.md) | `org.tizen.reminder` | UI + Service (Dual TPK) | 0/4 | 0 | 0 | 3 | ![Reminder](images/reminder.png) |
| W2 | [Settings](settings.md) | `org.tizen.settings` | UI + Service (Dual TPK) | 2/6 | 13 | 1 | 3 | ![Settings](images/settings.png) |
| W3 | [Art](art.md) | `org.tizen.art` | UI + Service (Dual TPK) | 3/3 | 1 | 0 | 3 | ![Art](images/art.png) |
| W3 | [Broadcast](broadcast.md) | `org.tizen.broadcast` | UI + Service (Dual TPK) | 13/18 | 17 | 0 | 3 | ![Broadcast](images/broadcast.png) |
| W3 | [Camera](camera.md) | `org.tizen.camera` | UI + Service (Dual TPK) | 2/1 | 0 | 0 | 3 | ![Camera](images/camera.png) |
| W3 | [Music](music.md) | `org.tizen.music` | UI + Service (Dual TPK) | 4/22 | 0 | 0 | 3 | ![Music](images/music.png) |
| W3 | [Video](video.md) | `org.tizen.video` | UI + Service (Dual TPK) | 7/8 | 4 | 0 | 3 | ![Video](images/video.png) |
| W4 | [Browser](browser.md) | `org.tizen.browser` | UI + Service (Dual TPK) | 12/1 | 0 | 0 | 3 | ![Browser](images/browser.png) |
| W4 | [Gaming](gaming.md) | `org.tizen.gaming` | UI + Service (Dual TPK) | 3/11 | 0 | 0 | 3 | ![Gaming](images/gaming.png) |
| W4 | [IoT (SmartThings)](iot.md) | `org.tizen.iot` | UI + Service (Dual TPK) | 5/10 | 0 | 0 | 3 | ![IoT (SmartThings)](images/iot.png) |
| W4 | [MultiView](multiview.md) | `org.tizen.multiview` | UI + Service (Dual TPK) | 11/3 | 0 | 0 | 3 | ![MultiView](images/multiview.png) |
| W4 | [ScreenShare](screenshare.md) | `org.tizen.screenshare` | UI 전용 (TPK) | 3/0 | 0 | 0 | 3 | ![ScreenShare](images/screenshare.png) |
| W5 | [AppAccount](appaccount.md) | `org.tizen.appaccount` | UI + Service (Dual TPK) | 1/3 | 0 | 0 | 3 | ![AppAccount](images/appaccount.png) |
| W5 | [Context (Service 전용)](context.md) | `org.tizen.context` | Service 전용 (TPK) | 0/4 | 4 | 0 | 0 | *(Headless)* |
| W5 | [Home](home.md) | `org.tizen.home` | UI 전용 (TPK) | 2/0 | 0 | 0 | 3 | ![Home](images/home.png) |
| W5 | [Plugin: App (독립 RPK)](plugin-app.md) | `org.tizen.plugin.app` | 독립 Plugin (RPK) | 0/0 | 11 | 0 | 0 | *(Headless)* |
| W5 | [Plugin: Control (독립 RPK)](plugin-control.md) | `org.tizen.plugin.control` | 독립 Plugin (RPK) | 0/0 | 2 | 0 | 0 | *(Headless)* |
| W5 | [Plugin: Screen (독립 RPK)](plugin-screen.md) | `org.tizen.plugin.screen` | 독립 Plugin (RPK) | 0/0 | 1 | 0 | 0 | *(Headless)* |
| W5 | [Presentation](presentation.md) | `org.tizen.presentation` | UI 전용 (TPK) | 1/0 | 0 | 0 | 3 | ![Presentation](images/presentation.png) |
| W5 | [Profile](profile.md) | `org.tizen.profile` | UI + Service (Dual TPK) | 1/3 | 0 | 0 | 3 | ![Profile](images/profile.png) |
| W5 | [SecurityCenter](securitycenter.md) | `org.tizen.securitycenter` | UI 전용 (TPK) | 0/0 | 0 | 6 | 3 | ![SecurityCenter](images/securitycenter.png) |
| W5 | [System](system.md) | `org.tizen.system` | UI + Service (Dual TPK) | 5/1 | 12 | 0 | 3 | ![System](images/system.png) |
