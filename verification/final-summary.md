# 최종 전수 검증 요약 (`dali-action-provider`, Wave 0 ~ Wave 5)

- **작성일**: 2026-12-20
- **저장소**: `dali-action-provider` (branch `main`, 원격 푸시 없음)
- **검증 타깃**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11); `armv7l`은 서명·ELF·`qemu-user` 단위 테스트까지 검증
- **ID 규칙**: 2026-12-20 이후 모든 패키지·앱 ID는 `org.tizen.<name>`입니다. `wave0.md` ~ `wave5.md`는 당시 ID(`org.tizen.dali.<name>`)를 이력으로 보존합니다([전환 보고서](armv7l-and-id-rename.md)).
- **빌드 기준**: 100% C++17, `-std=c++17 -Wall -Wextra -Werror` (**경고 0건, 오류 0건**)

---

## 1. 전체 마스터 플랜 달성 현황

| 항목 | 목표 | 달성 결과 | 상태 |
| :--- | :---: | :---: | :---: |
| 전체 패키지 빌드·서명·설치 | 25 패키지 + 카탈로그 RPK | **25/25 패키지 + `default-actions.w0` RPK** (`pkgcmd -l` 확인) | **PASS** |
| 도메인 TIDL 구현 | 192개 (`FG 85` + `BG 107`) | **192/192 구현** (`IoT_ShowMapView` `deprecated` 포함, 활성 191건 실기 E2E) | **PASS** |
| Plugin `.so` 구현 | 67개 (TPK 53 + RPK 14) | **67/67 구현** (`dali.plugin.bridge` + 독립 RPK 3종 실기 E2E) | **PASS** |
| `appControl` 구현 | 7개 (`Settings` 1 + `SecurityCenter` 6) | **7/7 구현** (`SecurityCenter` 6종 `launch_app` 실기 확인) | **PASS** |
| `Common_View` 3종 | 21 UI 앱 × 3종 = 63건 | **63/63 노출 및 실기 검증** (`context`는 순수 Service 앱) | **PASS** |
| GTest 단위 테스트 | 전 공통/도메인/플러그인 | **30개 스위트, 77/77 PASS (실패 0건)** + `verify_dlog.py` **6/6 PASS** | **PASS** |
| tizen-core 서브 스레드 TIDL | UI·Service Stub 워커 실행, 결정적 종료 | 21 UI `tidl-worker` + Service `ipc-worker` 실기 확인, `tidl_worker_stopped dropped=0` ([상세](opus-review-and-tizen-core.md)) | **PASS** |
| 구조화 `DALI_TRACE` + Aurum UI 자동화 | 21개 UI 앱 터치/포커스 + 로그 검증 | `pkgcmd -i` 복구 후 25/25 클린 재설치, **strict 21/21 PASS** (Aurum 입력 RPC는 `/dev/uinput` 부재로 evdev 폴백, [상세](opus-review-and-tizen-core.md)) | **PASS** |
| 안정성 · 로그 | 크래시 및 예상 외 E/F 0건 | **전 Wave `SIGSEGV`/`SIGABRT`/예상 외 `E`/`F` 로그 0건** | **PASS** |
| 한글 전용 문서화 | `README.md`, `docs/`, `verification/` | **한글 전용 문서 완비** | **PASS** |

---

## 2. Wave별 진행 및 검증 요약

| Wave | 범위 | 핵심 산출물 | 상세 보고서 |
| :---: | :--- | :--- | :--- |
| **W0** | 공통 기반·파이프라인 | `shared/{oneui-dali,action-common,service-common,plugin-common}`, `tizen_10.0` 오버레이, 카탈로그 RPK, `Settings` Dual-TPK + `dali.plugin.bridge` 실증 | [wave0.md](wave0.md) |
| **W1** | 25개 패키지 일괄 스캐폴딩 | 22 TPK + 3 RPK 스캐폴드·빌드·설치·`action-tool` 등록 100% 확인 | [wave1.md](wave1.md) |
| **W2** | 핵심 One UI 1차 (5개) | `Settings`(8t+13p+1a), `Calendar`(4t), `Reminder`(4t), `Photo`(12t+2p), `Health`(3t, ChartView) | [wave2.md](wave2.md) |
| **W3** | 미디어·방송 2차 (5개) | `Broadcast`(31t+17p), `Music`(26t), `Video`(15t+4p), `Art`(6t+1p), `Camera`(3t) | [wave3.md](wave3.md) |
| **W4** | 스마트홈·게이밍·멀티 3차 (5개) | `IoT`(15t), `Gaming`(14t), `MultiView`(14t), `Browser`(13t), `ScreenShare`(3t) | [wave4.md](wave4.md) |
| **W5** | 시스템·보안·RPK 4차 (7 TPK + 3 RPK) | `System`(6t+12p), `AppAccount`(4t), `Profile`(4t), `Context`(4t+4p, SVC), `Home`(2t), `Presentation`(1t), `SecurityCenter`(6a) + RPK 3종(`App` 11p, `Control` 2p, `Screen` 1p) | [wave5.md](wave5.md) |

---

## 3. 전체 GTest 스위트 집계 (**30개 스위트, 77/77 PASS**)

| 구분 | 스위트 | 통과 / 전체 |
| :--- | :--- | :---: |
| 공통 5 | `oneui-dali-tests`(10), `action-common-tests`(10), `action-common-worker-tests`(10), `service-common-tests`(5), `plugin-common-tests`(3) | **38 / 38** |
| Wave 2 (앱 5) | `settings-domain-tests`(2), `calendar-domain-tests`(2), `reminder-domain-tests`(1), `photo-domain-tests`(1), `health-domain-tests`(1) | **7 / 7** |
| Wave 3 (앱 5) | `broadcast-domain-tests`(2), `music-domain-tests`(2), `video-domain-tests`(2), `art-domain-tests`(2), `camera-domain-tests`(2) | **10 / 10** |
| Wave 4 (앱 5) | `iot-domain-tests`(2), `gaming-domain-tests`(2), `multiview-domain-tests`(2), `browser-domain-tests`(2), `screenshare-domain-tests`(2) | **10 / 10** |
| Wave 5 (앱 7 + RPK 3) | `system-domain-tests`(2), `appaccount-domain-tests`(1), `profile-domain-tests`(1), `context-domain-tests`(2), `home-domain-tests`(1), `presentation-domain-tests`(1), `securitycenter-domain-tests`(1), `plugin-app-tests`(1), `plugin-control-tests`(1), `plugin-screen-tests`(1) | **12 / 12** |
| **총계** | **30개 스위트** | **77 / 77 PASS** |

---

## 4. `tizen-ornn` 설치 패키지 확인 (`pkgcmd -l`)

`tizen-ornn`(`127.0.0.1:44097`)에 다음 **27개 패키지**(`org.tizen.<name>` 25개 + 카탈로그 RPK 2개)가 모두 정상 설치된 상태를 확인했습니다. 기존 `org.tizen.dali.*` 25개와 .NET 테스트 TPK 3개는 제거한 뒤 `org.tizen.<name>` 25개를 클린 재설치(`pkgcmd -i` **25/25 `end ok`**)했고 strict Aurum **21/21 PASS**를 다시 확인했습니다.

- **TPK (22개)**: `appaccount`, `art`, `broadcast`, `browser`, `calendar`, `camera`, `context`(SVC 전용), `gaming`, `health`, `home`(UI 전용), `iot`, `multiview`, `music`, `photo`, `presentation`(UI 전용), `profile`, `reminder`, `screenshare`(UI 전용), `securitycenter`(UI 전용), `settings`, `system`, `video`
- **Plugin RPK (3개)**: `org.tizen.plugin.app`, `org.tizen.plugin.control`, `org.tizen.plugin.screen`
- **카탈로그 RPK (2개)**: `org.tizen.action-framework.default-actions`, `org.tizen.action-framework.default-actions.w0`

---

## 5. 핵심 아키텍처 검증 성과 및 안전장치

1. **SMACK 경계 준수**: `tizen-action-plugin-launcher`(`SmackProcessLabel=System`) 우회 없이 `rpc-port` 브리지(`dali.plugin.bridge`)로 TPK 동봉 **53개 플러그인 전체**를 패키지 소유 서비스와 연동했습니다.
2. **UI↔Service↔Plugin 실시간 동기화**: SQLite WAL 트랜잭션 + `inotify`(`StateWatcher`) + `g_idle_add` 마샬링으로 UI 미기동 백그라운드 호출 및 실행 중 화면 즉시 갱신을 검증했습니다.
3. **고대비 One UI 시각화**: `1024x768` 실기 렌더링에서 `System`/`ScreenShare`/`Browser`의 중첩 `StackLayout` 고대비 바 미터와 전 21개 UI 앱 스크린샷을 확인했습니다.
4. **엄격한 JSON Schema 정합성**: `action-tool` 스키마 검증기에 맞춰 `ProfileScreen`, `HomePage`, `NudgeContent`, `App_ListRunning`/`Get`/`Launch`/`FindStoreApps`, `System_MuteBtSpeakerVolume` vs `Wifi` 래퍼 규격을 100% 일치시켰습니다.
5. **실행 안전 가드**: `plugin.control`은 VM 전원을 건드리지 않는 안전 시뮬레이션 상태만 토글하며, `plugin.app`은 `org.tizen.homescreen` 및 시스템 서비스 종료를 거부합니다.

---

## 6. 미검증 항목 및 잔여 한계

- **신규 `DALI_TRACE` TPK 재설치 및 라이브 시퀀스 검증**: 2026-12-20 `/run/esd/rpc/EventSystem` 소켓 복구 후 `pkgcmd -i`가 정상 동작하여 25/25 클린 재설치와 strict 21/21 PASS로 해소되었습니다([opus-review-and-tizen-core.md](opus-review-and-tizen-core.md)).
- **ko_KR 화면 확인**: 런타임 로캘 전환은 GTest로 검증했고, 타깃 시스템 언어 변경은 작업 권한 밖이라 화면 확인은 하지 않았습니다.
- **Aurum gRPC 입력 RPC (`click`/`tap`/`move`/`key`)**: `tizen-ornn` 커널(`6.12.80-tizen-qemu`)에 `/dev/uinput`이 없어 `ensureInputGenerator: -12`로 거부됩니다. 이에 따라 실기 21개 앱 클릭·포커스 검증은 게스트 Virtio Tablet/Keyboard evdev 폴백과 Aurum `takeScreenshot` 캡처 조합으로 21/21 PASS를 확인했습니다.
- **`IoT_ShowMapView`**: `action.seq`상 `deprecated` 상태로 직접 `action-tool` 호출 대신 C++ 구현 및 `iot-domain-tests` GTest로 검증했습니다.
- **외부 실서비스/하드웨어 연동**: 실제 BT/Wi-Fi 스피커 하드웨어 볼륨, 스토어 다운로드 서버, 물리 전원 제어, 실제 카메라/음성 인식 센서는 시뮬레이션/SQLite WAL 기반 도메인 모델로 대체 검증했습니다.
- **원격 푸시/Gerrit 업로드**: 요청 범위에 따라 모든 커밋은 로컬 `main` 브랜치에만 스택되어 있습니다.

---

## 5. `armv7l` 서명 패키징 (2026-12-20)

| 항목 | 결과 |
| :--- | :--- |
| 크로스 빌드 | 25개 패키지, `-std=c++17 -Wall -Wextra -Werror` **경고 0건, 오류 0건** |
| GTest | 30개 스위트 **77/77 PASS** (`qemu-arm-static`) |
| 서명 산출물 | `dist/armv7l/` TPK 22 + RPK 3 + 카탈로그 RPK 1 = **26/26 PASS** |
| ELF | 54개 전부 `ELF 32-bit LSB ... ARM, EABI5`, soft-float ABI |
| 실기 설치 | 미수행(`armv7l` 장치 없음) |

상세 내용과 산출물 표는 [ID 전환·`armv7l` 검증 보고서](armv7l-and-id-rename.md)를 참고하세요.
