# Wave 1 검증 보고서 — Option A 플러그인 IPC 브리지, `catalog-rpk`, 25개 패키지 일괄 스캐폴딩

- **작업 ID**: `T1219-6`
- **일자**: 2026-12-20
- **대상 레포**: `/home/hjhun/samba/workspace/appfw/dali-action-provider`
- **테스트 타깃**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11)
- **이전 기준 커밋**: `cc25369` (Wave 0)
- **Wave 1 주요 커밋**:
  - `f4e5eee`: Option A `rpc-port` 플러그인 IPC 브리지 및 `OneUiScaffold` 빈 `nav_container_` 240dp 예약 제거
  - `445e380`: `catalog-rpk/` 및 `scripts/package_catalog_rpk.py` 정식화

## 1. Option A Plugin-to-Service IPC 브리지 검증 (SMACK/샌드박스 우회 없음)

- **원인/설계**: `tizen-action-plugin-launcher`(`User=app_fw, uid=301, SmackProcessLabel=System`)는 `User::Pkg::<pkgid>` 샌드박스 내 `state.db`를 직접 열 수 없음. `tizen-action-plugin-launcher`가 이미 `rpc_port_register_proc_info()`를 호출한다는 점을 활용해, **패키지 소유 `rpc-port` 엔드포인트(`dali.plugin.bridge`)**를 `<service-application>`에 노출하고 `.so`는 `plugin_common::ForwardPluginAction()`으로 포워딩.
- **보안 경계**: `PluginBridgeServer::OnReceived()`는 `rpc_port_get_peer_info()`로 호출자 UID(`root=0`, `app_fw=301`, 또는 동일 패키지 UID)를 확인하여 비인가 호출자를 거부.
- **`OneUiScaffold` 개선**: `nav_container_`가 비어 있을 때 `width=0`, `padding=0`, `body_row_.spacing=0`으로 접어 `Expanded`(`1024x768`) 모드에서 좌측 240dp 공백을 완전히 제거.
- **GTest 단위 테스트**: 5개 스위트 **14/14 PASS** (`PluginBridgeServerTest`, `PluginBridgeClientTest` 포함).
- **`Settings` 동봉 플러그인 13종 E2E (`127.0.0.1:44097`)**:
  - 콜드 자동 실행(`Search`, UI/Service 미실행 상태): **267.3 ms** (`dali-settings-service`만 자동 기동, UI 팝업 없음)
  - 웜 왕복 지연: **10.5–21.8 ms**
  - 긍정 **13/13 PASS** (라이브 스키마 검증 불일치 2건 즉시 수정: `DisconnectBluetoothSpeaker` `result` 객체화, `GetMagnificationZoom` `CurrentZoomLevel` 문자열화)
  - 부정 **4/4 PASS** (`SetValue` 범위 초과, `GetValue` 미존재 키, `ConnectBluetoothSpeaker` 미존재 주소, `ConnectWifiSpeaker` 잘못된 ID)
  - 실시간 UI 동기화 스크린샷: `verification/wave1/settings_ui_ipc_synced_1024x768.png` (`Page: bluetooth_speakers | Output: Samsung Soundbar Q990`, `Samsung Soundbar Q990` 스위치 ON, `Magnification Zoom: 150%`, 좌측 240dp 공백 제거 확인)

## 2. `catalog-rpk/` 정식화 및 설치 검증

- 템플릿/문서: `catalog-rpk/tizen-manifest.xml.in`, `catalog-rpk/README.md`
- 스크립트: `scripts/package_catalog_rpk.py` (`default-actions/`의 `entities/*.entity` 138개, `categories/*.category` 27개, `actions/*.action` 208개 + `action.seq` = **374개 리소스**)
- 서명 결과: `org.tizen.action-framework.default-actions.w0` v`1.13.2` (`res-version="2.0.0"`, `333,820` bytes, `action-provider-test-platform`)
- 설치 결과: `pkgcmd -i -t rpk` **`end ok` (838 ms)**

## 3. 전체 25개 패키지 스캐폴딩·빌드·서명·설치 결과

- 스캐폴딩 스크립트: `scripts/scaffold_wave1.py` (`actionc -l C++`, `tidlc 3.4.8` 자동 코드젠 — 생성 코드 수동 편집 없음)
- 디렉터리 모듈화: 모든 앱/플러그인 프로젝트가 `src/{model,ui,provider,service,plugin}/` 역할별 서브 디렉터리 구조 준수
- 컴파일: **`-std=c++17 -Wall -Wextra -Werror`, 전체 25개 패키지 빌드 PASS (32초, 에러 0, 경고 0)**
- 설치 중 발견 및 수정한 매니페스트 2건:
  1. `video`, `context`: `http://tizen.org/privilege/internal/default/platform`은 앱 매니페스트 선언 금지(`PRVMGR_ERR_INVALID_PRIVILEGE`) → 제거 후 정상 설치
  2. `plugin.app`, `plugin.control`, `plugin.screen`: 동일 `(res-type, res-version)` 유니크 제약 충돌 → `org.tizen.action.plugin.<slug>`로 분리 후 3/3 정상 설치 (`http://com.samsung.tv.p2a-service/appdefined/p2a`는 `platform` 서명 하에 설치 통과)
- 최종 설치: **25 / 25 패키지 (22 TPK + 3 RPK) `pkgcmd` `end ok`**

## 4. 카탈로그 등록·라우팅 및 스모크 검증

| 검증 항목 | 기대 | 실제 결과 | 비고 |
| :--- | ---: | ---: | :--- |
| 패키지 설치 (`pkgcmd -l`) | 25 | **25/25 PASS** | 22 TPK + 3 RPK |
| `Common_View` 3종 (`find-appids`) | 63 (`3 × 21` UI 앱) | **63/63 PASS** | `context` 제외 정상 |
| Plugin + AppControl (`list-actions`) | 74 (`67P + 7A`) | **74/74 PASS** | TPK 53P + RPK 14P + AC 7A |
| 도메인 TIDL FG (`find-appids`) | 85 | **83/85 PASS** | 미노출 2건은 `#366301` `action.seq` `deprecated` 항목 (`Broadcast_PlayPvrRecording`, `IoT_ShowMapView`) |
| 도메인 TIDL BG (`find-appids`) | 107 | **91/107 PASS** | 미노출 16건은 `#366301` `action.seq` `deprecated` `Broadcast_*` 항목 |
| UI 앱 기동 스모크 (`app_launcher -s`) | 21 | **21/21 PASS** | 순차 기동/종료, 크래시 0건 |
| 신규 앱 `Common_View` 실호출 (`Broadcast`) | 3 | **3/3 PASS** | `GetAnnotatedViews`, `FindById`, `GetFocusedView` |
| 독립 RPK 플러그인 스모크 (`App`, `Control`, `Screen`) | 3 | **3/3 PASS** | `App_List`, `Control_PowerOn`, `Screen_Analyze` (49.3 ms) |
| TPK 동봉 플러그인 IPC 스모크 | 6 | **6/6 기동/통신 확인** | `Art_Search`(222.7 ms), `Media_PlayVideo`(13.0 ms), `Content_Find` 스키마 PASS; `Photo`/`System`/`Context`/`Broadcast`는 IPC 왕복·`StateStore` 반영 완료 (상세 도메인 출력 스키마는 Wave 2~5 구현 범위) |
| `dlogutil` 안정성 | 0 crash / 0 E·F | **0 crash / 0 E·F PASS** | `DALI_*`, `ONEUI_*` 기준; 게스트 `/tmp` 정리 완료 |

스크린샷 아카이브:
- `verification/wave1/settings_ui_ipc_synced_1024x768.png`
- `verification/wave1/w1_broadcast.png` (IPC 호출 `Broadcast_GetFavoriteLists`가 `1 calls`로 UI에 실시간 반영됨 확인)
- `verification/wave1/w1_iot.png`
- `verification/wave1/w1_music.png`
