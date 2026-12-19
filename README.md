# DALi One UI Action Provider 스위트

`tizen-action`(`#366301`, `00a7f38`) 최신 카탈로그를 기반으로 구현된 **100% C++17 Samsung One UI DALi 액션 프로바이더 스위트**입니다.
Wave 0부터 Wave 5까지 **총 25개 패키지(TPK 22개 + 독립 Plugin RPK 3개) + 카탈로그 RPK 1개** 전체의 구현, 단위 테스트(30개 스위트 **77/77 PASS**), 서명·패키징 및 `tizen-ornn` 실기 검증(Aurum strict **21/21 PASS**)을 완료했습니다.
TIDL Stub은 UI·Service 모두 `tizen-core` 전용 워커 스레드에서 실행됩니다([Opus 리뷰·tizen-core 보고서](verification/opus-review-and-tizen-core.md)).

---

## 1. 프로젝트 개요 및 핵심 수치

| 항목 | 수량 | 비고 |
| :--- | :---: | :--- |
| 전체 패키지 | **25** | Dual TPK 17개 + UI 전용 TPK 4개 + Service 전용 TPK 1개 + Plugin RPK 3개 |
| 카탈로그 RPK | **1** | `org.tizen.action-framework.default-actions.w0` (`#366301`) |
| 도메인 TIDL | **192** | FG `85`개 + BG `107`개 |
| Plugin (`.so`) | **67** | TPK 동봉 `53`개 + 독립 RPK `14`개 (`dali.plugin.bridge` IPC 연동) |
| `appControl` | **7** | `Settings` `1`개 + `SecurityCenter` `6`개 |
| `Common_View` 3종 | **63** | `21`개 UI 앱 × `3`종 (`context` 제외) |
| 단위 테스트 (GTest) | **30개 스위트 / 77 PASS** | 컴파일러 `-std=c++17 -Wall -Wextra -Werror` (경고 0건) |
| UI 실기 검증 | **Aurum strict 21/21 PASS** | `DALI_TRACE` 시퀀스 + 화면 diff + state generation, 클린 설치 기준 |
| 구조화 로그 검증기 | **`verify_dlog.py` 6/6 PASS** | `DALI_TRACE` 시퀀스·크래시·예상 외 `E`/`F`·negative 검증 |

---

## 2. 아키텍처 요약

- **공통 라이브러리 (`shared/`)** — TPK 자립성을 위해 정적 라이브러리(`.a`) 링크:
  - `oneui-dali`: Samsung One UI 6/7 디자인 토큰(Light/Dark), 반응형 Breakpoint(`Compact`/`Medium`/`Expanded`), 공통 컴포넌트(`OneUiScaffold`, `OneUiCard`, `OneUiListItem`, `OneUiSearchBar`, `OneUiEmptyState`)
  - `action-common`: `OneUiAppBase`(`DaliApplication` 상속), `Common_View` 3종 자동 레지스트리, SQLite WAL `StateStore` 및 `inotify` 변경 감지기, `tizen-core` TIDL 워커(`TizenCoreWorker`/`TidlWorkerHost`)
  - `service-common`: `ServiceAppBase`(`service_app_main` C++ 래퍼), Option A `rpc-port` 플러그인 브리지 서버(`PluginBridgeServer`)
  - `plugin-common`: 플러그인 `.so` C ABI 래퍼, Option A `rpc-port` 플러그인 브리지 클라이언트(`ForwardPluginAction`)
- **Dual-TPK FG/BG 분리**: `allowedBackground: true` 액션(107개)은 `<pkgid>.service`가 전담하여 UI 프로세스 기동 없이 백그라운드 응답합니다.
- **tizen-core 서브 스레드 TIDL**: UI는 `tidl-worker`, Service는 `ipc-worker` 스레드에서 Stub을 생성·`Listen`·해제하고, UI 갱신은 `PostToUi()`로 메인 루프에 위임합니다.
- **SMACK 안전 Plugin IPC**: `tizen-action-plugin-launcher`(`SmackProcessLabel=System`)에서 샌드박스 내 `state.db`를 직접 열지 않고 `rpc-port` 포트(`dali.plugin.bridge`)로 `<pkgid>.service`에 위임합니다.

상세 설계는 [아키텍처 문서](docs/architecture.md)를 참고하세요.

---

## 3. 전체 25개 패키지 + 카탈로그 RPK 표

| Wave | 패키지 ID | 포맷 | 구성 | TIDL (FG/BG) | Plugin | AppCtrl | `Common_View` |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| W0 | `org.tizen.action-framework.default-actions.w0` | RPK | 카탈로그 | — | — | — | — |
| W2 | `org.tizen.dali.settings` | TPK | UI + SVC | 2 / 6 | 13 | 1 | 3 |
| W2 | `org.tizen.dali.calendar` | TPK | UI + SVC | 0 / 4 | 0 | 0 | 3 |
| W2 | `org.tizen.dali.reminder` | TPK | UI + SVC | 0 / 4 | 0 | 0 | 3 |
| W2 | `org.tizen.dali.photo` | TPK | UI + SVC | 8 / 4 | 2 | 0 | 3 |
| W2 | `org.tizen.dali.health` | TPK | UI + SVC | 2 / 1 | 0 | 0 | 3 |
| W3 | `org.tizen.dali.music` | TPK | UI + SVC | 4 / 22 | 0 | 0 | 3 |
| W3 | `org.tizen.dali.video` | TPK | UI + SVC | 7 / 8 | 4 | 0 | 3 |
| W3 | `org.tizen.dali.broadcast` | TPK | UI + SVC | 13 / 18 | 17 | 0 | 3 |
| W3 | `org.tizen.dali.art` | TPK | UI + SVC | 3 / 3 | 1 | 0 | 3 |
| W3 | `org.tizen.dali.camera` | TPK | UI + SVC | 2 / 1 | 0 | 0 | 3 |
| W4 | `org.tizen.dali.iot` | TPK | UI + SVC | 5 / 10 | 0 | 0 | 3 |
| W4 | `org.tizen.dali.gaming` | TPK | UI + SVC | 3 / 11 | 0 | 0 | 3 |
| W4 | `org.tizen.dali.multiview` | TPK | UI + SVC | 11 / 3 | 0 | 0 | 3 |
| W4 | `org.tizen.dali.browser` | TPK | UI + SVC | 12 / 1 | 0 | 0 | 3 |
| W4 | `org.tizen.dali.screenshare` | TPK | UI | 3 / 0 | 0 | 0 | 3 |
| W5 | `org.tizen.dali.system` | TPK | UI + SVC | 5 / 1 | 12 | 0 | 3 |
| W5 | `org.tizen.dali.appaccount` | TPK | UI + SVC | 1 / 3 | 0 | 0 | 3 |
| W5 | `org.tizen.dali.profile` | TPK | UI + SVC | 1 / 3 | 0 | 0 | 3 |
| W5 | `org.tizen.dali.context` | TPK | SVC | 0 / 4 | 4 | 0 | 0 |
| W5 | `org.tizen.dali.home` | TPK | UI | 2 / 0 | 0 | 0 | 3 |
| W5 | `org.tizen.dali.presentation` | TPK | UI | 1 / 0 | 0 | 0 | 3 |
| W5 | `org.tizen.dali.securitycenter` | TPK | UI | 0 / 0 | 0 | 6 | 3 |
| W5 | `org.tizen.dali.plugin.app` | RPK | Plugin | — | 11 | 0 | 0 |
| W5 | `org.tizen.dali.plugin.control` | RPK | Plugin | — | 2 | 0 | 0 |
| W5 | `org.tizen.dali.plugin.screen` | RPK | Plugin | — | 1 | 0 | 0 |

패키지별 전체 액션 목록은 [전체 앱·플러그인 카탈로그](docs/apps-catalog.md)를 참고하세요.

---

## 4. 빌드 · 서명 · 배포 · 검증 절차

```bash
# 1. 카탈로그 RPK 패키징
python3 scripts/package_catalog_rpk.py --output /path/to/default-actions-catalog.rpk

# 2. x86_64 오버레이 sysroot 기반 슈퍼빌드 (-std=c++17 -Wall -Wextra -Werror)
cmake -S . -B /path/to/build-x86_64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -DBUILD_TIZEN_APPS=ON -DBUILD_TESTING=OFF -G Ninja
cmake --build /path/to/build-x86_64 -j$(nproc)

# 3. GTest 전체 빌드 (30개 스위트)
cmake -S . -B /path/to/build-tests \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -DBUILD_TIZEN_APPS=OFF -DBUILD_TESTING=ON \
  -DACTION_COMMON_WITH_DALI=OFF -DPLUGIN_COMMON_WITH_TIZEN=OFF \
  -DSERVICE_COMMON_WITH_TIZEN=OFF -G Ninja
cmake --build /path/to/build-tests -j$(nproc)

# 4. 서명 및 tizen-ornn 설치
python3 scripts/package_tpk.py --manifest ... --output /path/to/<pkg>.tpk --profile action-provider-test-platform
sdb -s 127.0.0.1:44097 install /path/to/<pkg>.tpk
```

상세 절차는 [빌드·패키징 가이드](docs/build-and-packaging.md)를 참고하세요.

---

## 5. 문서 및 검증 보고서

- **기술 문서**:
  - [아키텍처 설계](docs/architecture.md)
  - [빌드·서명·패키징 가이드](docs/build-and-packaging.md)
  - [전체 25개 패키지·액션 카탈로그](docs/apps-catalog.md)
- **검증 보고서**:
  - [최종 전수 검증 요약 (Wave 0~5)](verification/final-summary.md)
  - [Aurum UI 자동화 및 구조화 `dlog` 검증 보고서](verification/aurum-ui-and-log-verification.md)
  - [Opus 코드 리뷰 · tizen-core 서브 스레드 TIDL 검증 보고서](verification/opus-review-and-tizen-core.md)
  - [Wave 0 검증 보고서](verification/wave0.md) · [Wave 1](verification/wave1.md) · [Wave 2](verification/wave2.md) · [Wave 3](verification/wave3.md) · [Wave 4](verification/wave4.md) · [Wave 5](verification/wave5.md)
