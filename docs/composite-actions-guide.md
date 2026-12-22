# Composite Actions 샘플 가이드 (`Tv_Tizen.Action.Composite_*`)

`tizen-action`(1.13.0+, 카탈로그 DB v9)의 **Composite Action** 기능을
`dali-action-provider`의 실제 프로바이더 액션(Plugin / AppControl)에 적용해
구현·패키징·에뮬레이터 실기 검증까지 완료한 샘플 가이드입니다.

---

## 1. 개요 및 구성

Composite Action은 여러 로컬 단발성 Action을 순서대로 실행하고 하나의 결과를
반환하는 선언형 실행 계획입니다. 네이티브 프로바이더 앱에 부모용 콜백을 새로
구현하지 않고, 신뢰된 오버레이 리소스 패키지(`composite-actions`)에 `.action`
JSON만 선언해 배포합니다.

### 포함된 3종 샘플 (`composite-rpk/actions/`)

| 액션 이름 (`agentName`) | `operation` | 핵심 패턴 | 조합된 자식 Action |
| :--- | :---: | :--- | :--- |
| `Tv_Tizen.Action.Composite_GetAudioAndZoomStatus`<br>(`tv_composite_get_audio_and_zoom_status`) | `read` | 크로스 도메인 다단계 조회 (Plugin × 3) | `System_GetBtSpeakerVolume` → `System_GetWifiSpeakerVolume` → `Settings_GetMagnificationZoom` |
| `Tv_Tizen.Action.Composite_OpenNamedPhonePhotos`<br>(`tv_composite_open_named_phone_photos`) | `execute` | 목록 조회 → `select(casefold)` → 실행 (`requiresConfirmation: true`) | `Photo_ListPhoneDevices` → `select` → `Photo_OpenPhoneStorage` |
| `Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled`<br>(`tv_composite_apply_zoom_when_enabled`) | `write` | `when` 조건 분기 + Plugin/AppControl 하이브리드 (`requiresConfirmation: true`) | `Settings_GetMagnificationZoom` → `when(Enabled==true)` → `Settings_SetMagnificationZoom` |

### 관련 파일 위치

- 오버레이 매니페스트·샘플: `composite-rpk/tizen-manifest.xml.in`, `composite-rpk/actions/*.action`
- 패키징·서명 스크립트: `scripts/package_composite_rpk.py`
- 단위 테스트: `scripts/tests/test_composite_rpk.py`
- 에뮬레이터 실기 검증 스크립트: `scripts/verify_composite.py`
- 사전 빌드된 서명 패키지: `packages/x86_64/composite-actions.rpk`, `packages/armv7l/composite-actions.rpk`

---

## 2. Schema 작성 규칙 및 주의사항

Composite Action JSON은 `tizen-action`의 메타 스키마(`ActionValidator`)와
정적 매핑 검증기(`CheckCompositeMappings`)를 모두 통과해야 카탈로그에 공개됩니다.

### 2.1 필수·선택·금지 필드

- **필수 필드:**
  - `version`: `"v2"`, `type`: `"composite"`
  - `name`, `category`, `description`, `operation`(`read` | `search` | `execute` | `write` | `delete`)
  - `inputSchema`, `outputSchema` (`&` 참조 타입 금지)
  - `providerPrivilegeLevel`(`public` | `partner` | `platform`), `requiredPrivileges`(배열)
  - `requiresConfirmation`(bool): `execute`/`write`/`delete`이거나 확인이 필요한 자식이 있으면 `true`와 비어 있지 않은 `confirmationText`가 필수
  - `details`: `steps`(1~8개)와 `output`(객체)만 허용
- **선택 필드:** `agentName`, `agentVisible`, `keyword`(최대 16개), `consent`
- **금지 필드:** `allowedFanout`, `requiresVisible`, `requiresRunning`, `eventSchema` (`false`라도 선언 시 설치 실패)
- **제약:** 중복 JSON 키 금지, 객체/배열 중첩 깊이 최대 32, 쓰기 계열(`execute`/`write`/`delete`)은 **마지막 호출 단계**에만 허용

### 2.2 실전에서 반드시 확인해야 하는 3가지 함정

1. **모든 자식 Action에 `operation` 선언 필수**
   - 자식 Action에 `"operation"`이 없으면 `tizen-action`이 Composite 계획을 숨깁니다.
   - 이 저장소에서는 샘플의 자식으로 사용하는 6개 `.action` 파일(`Photo_ListPhoneDevices`, `Photo_OpenPhoneStorage`, `System_GetBtSpeakerVolume`, `System_GetWifiSpeakerVolume`, `Settings_GetMagnificationZoom`, `Settings_SetMagnificationZoom`)에 각각 `read`/`execute`/`write`를 명시했습니다.
2. **부모 `outputSchema.required` ↔ 자식 스키마 `required` 정적 일치**
   - `tizen-action`의 `CheckCompositeMappings`는 부모 `outputSchema.required`에 포함된 모든 필드가 **자식 스키마에서도 정적으로 `required`인 필드**(또는 부모 `inputSchema.required`)에서 매핑되는지 검사합니다.
   - 예를 들어 `Settings_GetMagnificationZoom`의 `Enabled`나 `Photo_OpenPhoneStorage`의 `mount_path`·`message`는 자식 스키마에서 선택 필드이므로, 부모 `outputSchema.properties`에는 포함하되 `required`에서는 제외해야 `invalid_mapping`으로 숨겨지지 않습니다.
3. **`when`으로 건너뛴 단계의 결과 참조 금지**
   - 조건부 단계가 건너뛰어진 뒤 `details.output`이나 후속 단계가 해당 단계의 출력을 참조하면 `skipped_step_reference` 오류가 발생합니다.
   - `Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled`에서는 `output`이 항상 실행되는 `current` 단계와 `input`만 참조하도록 설계해, `when`이 `false`여도 정상 응답을 반환합니다.

---

## 3. 샘플별 상세 설명

### 3.1 `Tv_Tizen.Action.Composite_GetAudioAndZoomStatus` (크로스 도메인 조회)

서로 다른 두 프로바이더(`org.tizen.system`, `org.tizen.settings`)의 읽기 Plugin 3개를
단일 호출로 묶어 요약 객체를 반환합니다.

```json
"details": {
  "steps": [
    { "id": "bt",   "action": "Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume",    "arguments": {} },
    { "id": "wifi", "action": "Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume",  "arguments": {} },
    { "id": "zoom", "action": "Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom","arguments": {} }
  ],
  "output": {
    "btLevel": "{{bt.result.Level}}",
    "btMuted": "{{bt.result.Muted}}",
    "wifiLevel": "{{wifi.result.Level}}",
    "wifiMuted": "{{wifi.result.Muted}}",
    "zoomLevel": "{{zoom.CurrentZoomLevel}}",
    "zoomEnabled": "{{zoom.Enabled}}"
  }
}
```

### 3.2 `Tv_Tizen.Action.Composite_OpenNamedPhonePhotos` (`select(casefold)` 매칭)

`Photo_ListPhoneDevices`가 반환한 `devices` 배열에서 `select` 단계가 `device_name`을
대소문자 무시(`mode: "casefold"`)로 매칭하고, 일치한 1건의 `device_name`·`device_mac`을
`Photo_OpenPhoneStorage`에 전달합니다. 일치 항목이 없으면 `reason: "no_match"`,
`delivery: "not_sent"`, `executionMayHaveOccurred: false`로 안전하게 중단됩니다.

```json
"details": {
  "steps": [
    { "id": "list", "action": "Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices", "arguments": {} },
    {
      "id": "pick",
      "select": {
        "from": "{{list.devices}}",
        "match": { "device_name": "{{input.deviceName}}" },
        "mode": "casefold"
      }
    },
    {
      "id": "open",
      "action": "Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage",
      "arguments": {
        "device_name": "{{pick.device_name}}",
        "device_mac": "{{pick.device_mac}}"
      }
    }
  ],
  "output": {
    "deviceName": "{{pick.device_name}}",
    "deviceMac": "{{pick.device_mac}}",
    "status": "{{open.status}}",
    "mountPath": "{{open.mount_path}}",
    "message": "{{open.message}}"
  }
}
```

### 3.3 `Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled` (`when` 조건부 쓰기)

1단계(Plugin)로 현재 확대 기능 활성화 여부(`Enabled`)를 읽고, 2단계(AppControl)는
`when: { "left": "{{current.Enabled}}", "equals": true }` 조건이 참일 때만 실행합니다.
Plugin과 AppControl을 하나의 Composite 계획으로 연결하는 하이브리드 패턴입니다.

---

## 4. 패키징, 설치 및 검증 방법

### 4.1 오버레이 RPK 빌드·서명

Composite 오버레이는 `package="composite-actions"`, `type="rpk"`,
`res-type="org.tizen.action.composite-overlay"` 및 **플랫폼 서명**이 필요합니다.

```bash
# 단위 테스트 (스키마 검증 + 매니페스트/RPK 구조)
python3 -m unittest scripts/tests/test_composite_rpk.py -v

# 플랫폼 서명된 composite-actions.rpk 생성
python3 scripts/package_composite_rpk.py --output dist/x86_64/composite-actions.rpk
```

### 4.2 에뮬레이터 사전 조건 (DB v9) 및 설치

`tizen-action 1.13.0+` 환경에서 액션 카탈로그 DB가 v8이라면 설치 전 DB v9로
업그레이드해야 합니다(`DB 9 required` 오류 방지).

```bash
# 1. DB v9 업그레이드 확인 (필요 시 1회)
sdb -s <serial> shell "sh /usr/share/upgrade/scripts/501.tizen_action_db_upgrade.sh"

# 2. 수정된 자식 프로바이더 TPK 3종 + composite-actions.rpk 설치
sdb -s <serial> install packages/x86_64/org.tizen.photo.tpk
sdb -s <serial> install packages/x86_64/org.tizen.system.tpk
sdb -s <serial> install packages/x86_64/org.tizen.settings.tpk
sdb -s <serial> install packages/x86_64/composite-actions.rpk
```

### 4.3 `action-tool` 수동 호출 및 자동 검증

```bash
# 자동 전수 검증 (3종 get-action, execute/invoke, casefold, no_match, when true/false, appid 거부)
python3 scripts/verify_composite.py --serial <serial>

# 수동 호출 예시
sdb -s <serial> shell 'action-tool get-action --json Tv_Tizen.Action.Composite_GetAudioAndZoomStatus'
sdb -s <serial> shell 'action-tool invoke --json '\''{"id":1,"params":{"name":"tv_composite_get_audio_and_zoom_status","arguments":{}}}'\'''
sdb -s <serial> shell 'action-tool execute --json '\''{"id":2,"params":{"name":"Tv_Tizen.Action.Composite_OpenNamedPhonePhotos","arguments":{"deviceName":"galaxy s25 ultra"}}}'\'''
```

---

## 5. `tizen-ornn` 실기 검증 결과 (`tizen-action 1.13.2`, 2026-12-22)

- **단위 테스트 (`scripts/tests/`):** 86/86 PASS (`test_composite_rpk.py` 4/4 포함)
- **아티팩트 검증 (`verify_artifacts.py`):** `x86_64` 27/27 PASS, `armv7l` 27/27 PASS (각 54 ELF + `composite-actions.rpk`)
- **실기 검증 (`verify_composite.py --serial 127.0.0.1:34847`):**
  - `get-action` 3종 등록 확인 PASS
  - `Tv_Tizen.Action.Composite_GetAudioAndZoomStatus` (`execute` / `invoke`): `{"btLevel": 33, "btMuted": false, "wifiLevel": 1, "wifiMuted": false, "zoomLevel": "140", "zoomEnabled": true}` (개별 네이티브 호출과 완전 일치)
  - `Tv_Tizen.Action.Composite_OpenNamedPhonePhotos`:
    - `"galaxy s25 ultra"`(`casefold`): `{"deviceName": "Galaxy S25 Ultra", "deviceMac": "11:22:33:44:55:01", "status": "connected", "mountPath": "/mnt/storageshare/11:22:33:44:55:01", "message": "Mounted storage for Galaxy S25 Ultra"}`
    - `"NonExistent Phone 999"`: `isError=true`, `reason="no_match"`, `stepId="pick"`, `delivery="not_sent"`, `executionMayHaveOccurred=false`
  - `Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled`:
    - `Enabled=true` (`130` → `160`): 변경 반영 확인
    - `Enabled=false` (`100` → 요청 `180`): `when` 스킵으로 `100` 유지 확인 후 원래 상태 복구
  - 네거티브(`params.appid` 전달): `Composite actions do not accept provider selectors` 거부 확인

### 5.1 실제 `dlogutil` 런타임 실행 로그 (`tizen-ornn`)

`dlogutil -c` 후 `verify_composite.py` 실행 시 수집한 `dlogutil -v threadtime` 트레이스로,
부모 Composite 요청이 자식 Plugin 런처(`TIZEN_ACTION` / `DALI_TRACE`)와 AppControl UI 앱(`DALI_SETTINGS_UI`)으로
실제 디스패치·분기되는 동작을 확인할 수 있습니다.

**Sample 1 (`Tv_Tizen.Action.Composite_GetAudioAndZoomStatus`, `execution_id=20`, 35.5 ms):**
```text
13:29:47.128 I/TIZEN_ACTION (P206184): Run plugin action Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume
13:29:47.130 I/DALI_TRACE   (P206184): evt=action_in target=Tv_Tizen.Action.Plugin.System_GetBtSpeakerVolume status=ok detail=source=plugin
13:29:47.139 I/TIZEN_ACTION (P206184): Run plugin action Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume
13:29:47.140 I/DALI_TRACE   (P206184): evt=action_in target=Tv_Tizen.Action.Plugin.System_GetWifiSpeakerVolume status=ok detail=source=plugin
13:29:47.149 I/TIZEN_ACTION (P206184): Run plugin action Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom
13:29:47.151 I/DALI_TRACE   (P206184): evt=action_in target=Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom status=ok detail=source=plugin
13:29:47.155 I/TIZEN_ACTION (P206219): [action-trace] phase=first_reply action=Tv_Tizen.Action.Composite_GetAudioAndZoomStatus execution_id=20 elapsed_ms=35.464
```

**Sample 2 (`Tv_Tizen.Action.Composite_OpenNamedPhonePhotos` — `casefold` 일치 250.4 ms vs `no_match` 14.3 ms):**
```text
# casefold 일치 (execution_id=30): ListPhoneDevices -> select 매칭 -> OpenPhoneStorage 실행
13:29:47.484 I/TIZEN_ACTION (P206184): Run plugin action Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices
13:29:47.721 I/TIZEN_ACTION (P206184): Run plugin action Tv_Tizen.Action.Plugin.Photo_OpenPhoneStorage
13:29:47.726 I/TIZEN_ACTION (P206242): [action-trace] phase=first_reply action=Tv_Tizen.Action.Composite_OpenNamedPhonePhotos execution_id=30 elapsed_ms=250.398

# no_match (execution_id=31): ListPhoneDevices만 실행, OpenPhoneStorage 미호출(delivery=not_sent)
13:29:47.857 I/TIZEN_ACTION (P206184): Run plugin action Tv_Tizen.Action.Plugin.Photo_ListPhoneDevices
13:29:47.864 I/TIZEN_ACTION (P206253): [action-trace] phase=first_reply action=Tv_Tizen.Action.Composite_OpenNamedPhonePhotos execution_id=31 elapsed_ms=14.307
```

**Sample 3 (`Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled` — `when=true` 20.2 ms vs `when=false` 스킵):**
```text
# when=true (execution_id=41): Plugin 조회 -> 내부 자식 ID(2147483625)로 AppControl 전달 -> UI 반영
13:29:48.255 I/TIZEN_ACTION   (P206184): Run plugin action Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom
13:29:48.261 D/TIZEN_ACTION   (P204545): [ExecPolicy] started action=Tv_Tizen.Action.AppControl.Settings_SetMagnificationZoom id=2147483625 active=1/5
13:29:48.264 I/DALI_SETTINGS_UI (P205145): AppControl Tv_Tizen.Action.AppControl.Settings_SetMagnificationZoom (percentage=160) -> ok=1
13:29:48.266 I/TIZEN_ACTION   (P206266): [action-trace] phase=first_reply action=Tv_Tizen.Action.Composite_ApplyZoomWhenEnabled execution_id=41 elapsed_ms=20.223

# when=false: Settings_GetMagnificationZoom만 실행되고 AppControl 호출 없음(스킵)
13:29:48.830 I/TIZEN_ACTION   (P206184): Run plugin action Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom
13:29:48.833 I/DALI_TRACE     (P206184): evt=action_in target=Tv_Tizen.Action.Plugin.Settings_GetMagnificationZoom status=ok detail=source=plugin
```
