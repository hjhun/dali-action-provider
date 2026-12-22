# Settings (`org.tizen.settings`)

디스플레이·사운드·네트워크·Bluetooth·접근성(화면 확대) 설정과 13개 설정 플러그인·AppControl을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.settings` |
| **Wave / 포맷** | W2 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light One UI |
| **UI 앱 ID** | `org.tizen.settings` |
| **Service 앱 ID** | `org.tizen.settings.service` |
| **액션 수량** | FG TIDL `2` · BG TIDL `6` · Plugin `13` · AppControl `1` · `Common_View` `3` |
| **소스 경로** | `apps/settings/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.settings.tpk` · `packages/armv7l/org.tizen.settings.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (설정 메인) | 세부 화면 — Sound Output 카테고리 선택 (`Nav: Sound Output`) |
| :---: | :---: |
| ![기본 화면 (설정 메인)](images/settings.png) | ![세부 화면 — Sound Output 카테고리 선택 (`Nav: Sound Output`)](images/settings_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (2건)

- `Tv_Tizen.Action.Settings_OpenBluetoothDeviceList`
- `Tv_Tizen.Action.Settings_OpenBluetoothSpeakerList`

### BG TIDL (6건)

- `Tv_Tizen.Action.Settings_ConnectBluetoothDevice`
- `Tv_Tizen.Action.Settings_ConnectLastBluetoothSpeakers`
- `Tv_Tizen.Action.Settings_DisconnectBluetoothDevice`
- `Tv_Tizen.Action.Settings_GetPairedBluetoothDevices`
- `Tv_Tizen.Action.Settings_ScanBluetoothDevices`
- `Tv_Tizen.Action.Settings_UnpairBluetoothDevice`

### Plugin 액션 (13건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.Settings_ConnectBluetoothSpeaker` | `—` | `libaction-settings-bluetooth-speaker.so` | `speaker`, `Mode` | Switch the TV sound output to a paired Bluetooth audio device, connecting it first when needed, and report th… |
| `Tv_Tizen.Action.Plugin.Settings_ConnectQSymphony` | `—` | `libnetworkspeaker-plugin-actions.so` | — | Turn on Q-Symphony so a Samsung soundbar plays audio together with the TV, using the connection already confi… |
| `Tv_Tizen.Action.Plugin.Settings_ConnectWifiSpeaker` | `—` | `libnetworkspeaker-plugin-actions.so` | `SpeakerID` | Connect a Wi-Fi (multiroom) speaker by SpeakerID |
| `Tv_Tizen.Action.Plugin.Settings_DisconnectBluetoothSpeaker` | `—` | `libaction-settings-bluetooth-speaker.so` | `speaker` | Disconnect the Bluetooth link of paired Bluetooth audio devices; with speaker.Address from Tv_Tizen.Action.Pl… |
| `Tv_Tizen.Action.Plugin.Settings_DisconnectQSymphony` | `—` | `libnetworkspeaker-plugin-actions.so` | — | Turn off Q-Symphony so the Samsung soundbar stops playing audio together with the TV |
| `Tv_Tizen.Action.Plugin.Settings_DisconnectWifiSpeaker` | `—` | `libnetworkspeaker-plugin-actions.so` | — | Disconnect the currently connected Wi-Fi (multiroom) speaker |
| `Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom` | `read` | `libaction-magnification-get-zoom.so` | — | Get the current magnification screen zoom percentage of the Graphic Zoom feature. Returns the active zoom per… |
| `Tv_Tizen.Action.Plugin.Settings_GetPairedBluetoothSpeakers` | `—` | `libaction-settings-bluetooth-speaker.so` | — | List paired Bluetooth audio devices with each device's Address, Name, connection state and kind, to pick the… |
| `Tv_Tizen.Action.Plugin.Settings_GetValue` | `—` | `libsettings-plugin-actions.so` | `menuId` | Get the current value of a TV Settings item by a menu_id from Settings_Search. Returns the raw value and the… |
| `Tv_Tizen.Action.Plugin.Settings_Open` | `—` | `libsettings-plugin-actions.so` | `menuId`, `focusOnly` | Open TV Settings at a menu_id from Settings_Search, or its first screen if omitted. With no menuId, Settings… |
| `Tv_Tizen.Action.Plugin.Settings_OpenBluetoothSpeakerList` | `—` | `libaction-settings-bluetooth-speaker.so` | — | Open the TV's Bluetooth speaker list screen showing paired Bluetooth audio devices and nearby ones available… |
| `Tv_Tizen.Action.Plugin.Settings_Search` | `—` | `libsettings-plugin-actions.so` | `query` | Find TV Settings items by keyword. Use it to read or change any TV setting that has no action of its own. Ret… |
| `Tv_Tizen.Action.Plugin.Settings_SetValue` | `—` | `libsettings-plugin-actions.so` | `menuId`, `value` | Set a TV Settings item. Take menuId and value from Settings_Search: value must be an enabled value in its All… |

### AppControl 액션 (1건)

| 액션 이름 | `operation` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- |
| `Tv_Tizen.Action.AppControl.Settings_SetMagnificationZoom` | `write` | `percentage` | Set the magnification screen zoom percentage from 110% to 200%, or use 100% to disable magnification and term… |

### `Common_View` (3건)

UI 트리의 주석(`AnnotatedView`)과 포커스 상태를 조회하는 공통 액션입니다.

- `Common_Tizen.Action.View_FindById`
- `Common_Tizen.Action.View_GetAnnotatedViews`
- `Common_Tizen.Action.View_GetFocusedView`

### 연관 Composite Action

이 앱의 액션은 [Composite Actions 샘플 가이드](../composite-actions-guide.md)의 다음 계획에서 자식으로 사용됩니다:

- `Tv_Tizen.Action.Composite_GetAudioAndZoomStatus` — BT/Wi-Fi 스피커 볼륨 + 화면 확대 상태 일괄 조회
- `Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled` — `when` 조건부 화면 확대 비율 변경 (Plugin + AppControl)

## 4. 선언된 Tizen 권한

- `http://tizen.org/privilege/appmanager.launch`
- `http://tizen.org/privilege/datasharing`

## 5. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.settings.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.settings"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.Settings_ConnectBluetoothSpeaker\", \"arguments\": {\"speaker\": \"<value>\"}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.settings\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/settings/tests/settings_store_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
