# System (`org.tizen.system`)

Master/BT/Wi-Fi/AV Receiver/USB 볼륨 믹서, 고대비 바 미터 및 12개 오디오 볼륨 플러그인을 제공하는 프로바이더 앱입니다.

---

## 1. 패키지 개요

| 항목 | 내용 |
| :--- | :--- |
| **패키지 ID** | `org.tizen.system` |
| **Wave / 포맷** | W5 · TPK |
| **구성 / 테마** | UI + Service (Dual TPK) · Light/Dark Hero |
| **UI 앱 ID** | `org.tizen.system` |
| **Service 앱 ID** | `org.tizen.system.service` |
| **액션 수량** | FG TIDL `5` · BG TIDL `1` · Plugin `12` · AppControl `0` · `Common_View` `3` |
| **소스 경로** | `apps/system/` |
| **사전 빌드 패키지** | `packages/x86_64/org.tizen.system.tpk` · `packages/armv7l/org.tizen.system.tpk` |

## 2. UI 스크린샷 (`winfo -dump_screen`)

| 기본 화면 (오디오 볼륨 믹서) | 세부 화면 — Master 50% 프리셋 적용 (`Master: Preset 50%`) |
| :---: | :---: |
| ![기본 화면 (오디오 볼륨 믹서)](images/system.png) | ![세부 화면 — Master 50% 프리셋 적용 (`Master: Preset 50%`)](images/system_detail.png) |

## 3. 제공 액션 목록

### FG TIDL (5건)

- `Tv_Tizen.Action.System_LowerVolume`
- `Tv_Tizen.Action.System_MuteVolume`
- `Tv_Tizen.Action.System_RaiseVolume`
- `Tv_Tizen.Action.System_SetVolume`
- `Tv_Tizen.Action.System_UnmuteVolume`

### BG TIDL (1건)

- `Tv_Tizen.Action.System_GetVolume`

### Plugin 액션 (12건)

| 액션 이름 | `operation` | `.so` | 주요 입력 | 설명 |
| :--- | :---: | :--- | :--- | :--- |
| `Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume` | `read` | `libbt-volume-plugin-action.so` | — | Get volume level and mute state of the Bluetooth speaker or headset output; Level is -1 when that output cann… |
| `Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume` | `read` | `libnetworkspeaker-plugin-actions.so` | — | Get volume level and mute state of the Wi-Fi (multiroom) speaker output, as last reported by the speaker, so… |
| `Tv_Tizen.Action.Plugin.System_LowerBtSpeakerVolume` | `—` | `libbt-volume-plugin-action.so` | `step` | Lower volume of the Bluetooth speaker or headset output by step; returns the resulting Volume, clamped to the… |
| `Tv_Tizen.Action.Plugin.System_LowerWifiSpeakerVolume` | `—` | `libnetworkspeaker-plugin-actions.so` | `step` | Lower volume of the Wi-Fi (multiroom) speaker output by step; returns the resulting Volume, clamped to the su… |
| `Tv_Tizen.Action.Plugin.System_MuteBtSpeakerVolume` | `—` | `libbt-volume-plugin-action.so` | — | Mute the Bluetooth speaker or headset output; fails with unavailable: when that output is not active |
| `Tv_Tizen.Action.Plugin.System_MuteWifiSpeakerVolume` | `—` | `libnetworkspeaker-plugin-actions.so` | — | Mute the Wi-Fi (multiroom) speaker output; fails with unavailable: when that output is not active |
| `Tv_Tizen.Action.Plugin.System_RaiseBtSpeakerVolume` | `—` | `libbt-volume-plugin-action.so` | `step` | Raise volume of the Bluetooth speaker or headset output by step; returns the resulting Volume, clamped to the… |
| `Tv_Tizen.Action.Plugin.System_RaiseWifiSpeakerVolume` | `—` | `libnetworkspeaker-plugin-actions.so` | `step` | Raise volume of the Wi-Fi (multiroom) speaker output by step; returns the resulting Volume, clamped to the su… |
| `Tv_Tizen.Action.Plugin.System_SetBtSpeakerVolume` | `—` | `libbt-volume-plugin-action.so` | `level` | Set the volume level of the Bluetooth speaker or headset output; returns the resulting Volume, clamped to the… |
| `Tv_Tizen.Action.Plugin.System_SetWifiSpeakerVolume` | `—` | `libnetworkspeaker-plugin-actions.so` | `level` | Set the volume level of the Wi-Fi (multiroom) speaker output; returns the resulting Volume, clamped to the su… |
| `Tv_Tizen.Action.Plugin.System_UnmuteBtSpeakerVolume` | `—` | `libbt-volume-plugin-action.so` | — | Unmute the Bluetooth speaker or headset output; fails with unavailable: when that output is not active |
| `Tv_Tizen.Action.Plugin.System_UnmuteWifiSpeakerVolume` | `—` | `libnetworkspeaker-plugin-actions.so` | — | Unmute the Wi-Fi (multiroom) speaker output; fails with unavailable: when that output is not active |

### `Common_View` (3건)

UI 트리의 주석(`AnnotatedView`)과 포커스 상태를 조회하는 공통 액션입니다.

- `Common_Tizen.Action.View_FindById`
- `Common_Tizen.Action.View_GetAnnotatedViews`
- `Common_Tizen.Action.View_GetFocusedView`

### 연관 Composite Action

이 앱의 액션은 [Composite Actions 샘플 가이드](../composite-actions-guide.md)의 다음 계획에서 자식으로 사용됩니다:

- `Tv_Tizen.Action.Composite_GetAudioAndZoomStatus` — BT/Wi-Fi 스피커 볼륨 + 화면 확대 상태 일괄 조회

## 4. 선언된 Tizen 권한

- `http://tizen.org/privilege/appmanager.launch`
- `http://tizen.org/privilege/datasharing`

## 5. 설치 및 실행 예시

```bash
# 패키지 설치 (x86_64 에뮬레이터 기준)
sdb -s <serial> install packages/x86_64/org.tizen.system.tpk

# UI 앱 직접 실행
sdb -s <serial> shell "app_launcher -s org.tizen.system"

# action-tool 호출 예시
sdb -s <serial> shell "action-tool execute --json '{\"id\": 1, \"params\": {\"name\": \"Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume\", \"arguments\": {}}}'"
sdb -s <serial> shell "action-tool execute --json '{\"id\": 2, \"params\": {\"name\": \"Common_Tizen.Action.View_GetAnnotatedViews\", \"appid\": \"org.tizen.system\", \"arguments\": {}}}'"
```

## 6. 단위 테스트

- `apps/system/tests/system_model_test.cc`

---

[← 전체 앱 가이드 목록으로 돌아가기](README.md)
