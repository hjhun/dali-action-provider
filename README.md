# DALi One UI Action Provider 스위트

`tizen-action`(`#366301`, `00a7f38`) 최신 카탈로그를 기반으로 구현된 **100% C++17 Samsung One UI DALi 액션 프로바이더 스위트**입니다.
Wave 0부터 Wave 5까지 **총 25개 패키지(TPK 22개 + 독립 Plugin RPK 3개) + 카탈로그 RPK 1개** 전체의 구현, 단위 테스트(32개 스위트 **146/146 PASS**, Python **82/82 PASS**), 서명·패키징 및 `tizen-ornn` 실기 검증(Aurum strict **21/21 PASS**)을 완료했습니다.
단위 테스트, 서명·패키징, 실기 결과는 모두 2026-12-21 최종 코드 기준입니다. `x86_64`는 `tizen-ornn`에 클린 설치해 검증했고, `armv7l`은 빌드·서명·산출물 검사까지 확인했습니다(ARM 실기 실행은 하지 않음).
TIDL Stub은 UI·Service 모두 `tizen-core` 전용 워커 스레드에서 실행됩니다([Opus 리뷰·tizen-core 보고서](verification/opus-review-and-tizen-core.md)).
모든 패키지·앱 ID는 `org.tizen.<name>`(서비스는 `org.tizen.<name>.service`) 형식이며, `x86_64`와 `armv7l` 서명 산출물을 각각 `dist/x86_64/`, `dist/armv7l/`에 생성합니다([ID 전환·`armv7l` 검증 보고서](verification/armv7l-and-id-rename.md)).

---

## 1. 프로젝트 개요 및 핵심 수치

| 항목 | 수량 | 비고 |
| :--- | :---: | :--- |
| 전체 패키지 | **25** | Dual TPK 17개 + UI 전용 TPK 4개 + Service 전용 TPK 1개 + Plugin RPK 3개 |
| 카탈로그 RPK | **1** | `org.tizen.action-catalog` (`#366301`) |
| 도메인 TIDL | **192** | FG `85`개 + BG `107`개 |
| Plugin (`.so`) | **67** | TPK 동봉 `53`개 + 독립 RPK `14`개 (`dali.plugin.bridge` IPC 연동) |
| `appControl` | **7** | `Settings` `1`개 + `SecurityCenter` `6`개 |
| `Common_View` 3종 | **63** | `21`개 UI 앱 × `3`종 (`context` 제외) |
| 단위 테스트 (GTest) | **32개 스위트 / 146 PASS** | 컴파일러 `-std=c++17 -Wall -Wextra -Werror` (경고 0건) |
| UI 실기 검증 | **Aurum strict 21/21 PASS** | `DALI_TRACE` 시퀀스 + 화면 diff + state generation, 클린 설치 기준 |
| 서명·산출물 검증 | **`x86_64`·`armv7l` 각 26/26 PASS** | 패키지별 최저 레벨 서명: platform 13 / partner 7 / public 5 + 카탈로그(platform). 아키텍처별 ELF 54개 |
| `armv7l` 빌드 | **경고 0건** | `arm-linux-gnueabi-gcc` 14.2 (softfp), ELF 54개 전부 ARM EABI5 |
| 프레임워크 경유 액션 실기 | **AppControl 7/7, Plugin 67/67** | `action-tool` → `tizen-action` 경유. 브리지는 launcher만 허용하고 비인가 호출자 5종은 거부 |
| 크기 (bin/lib 합계) | **`armv7l` 80.3MB → 19.3MB, `x86_64` 95.6MB → 35.2MB** | 심볼 분리 후 기준. 서명 패키지 합계(26개)는 `armv7l` 17.7MB → 7.3MB, `x86_64` 20.3MB → 10.2MB. 플러그인 `.so` 15개는 DALi 의존 없음 |
| 구조화 로그 검증 | **`verify_dlog.py` PASS** | 최종 실기 로그에서 이 스위트의 크래시 0건, 예상 외 `E`/`F` 0건(의도한 거부 로그 3건 제외) |

---

## 2. 아키텍처 요약

- **공통 라이브러리 (`shared/`)** — TPK 자립성을 위해 정적 라이브러리(`.a`) 링크:
  - `oneui-dali`: Samsung One UI 6/7 디자인 토큰(Light/Dark), 반응형 Breakpoint(`Compact`/`Medium`/`Expanded`), 공통 컴포넌트(`OneUiScaffold`, `OneUiCard`, `OneUiListItem`, `OneUiSearchBar`, `OneUiEmptyState`)
  - `action-core`(`shared/action-common`): SQLite WAL `StateStore`, `inotify` 변경 감지기, view 레지스트리, `tizen-core` TIDL 워커(`TizenCoreWorker`/`TidlWorkerHost`). DALi·앱 프레임워크에 의존하지 않아 Service와 플러그인이 링크합니다.
  - `action-ui`(`shared/action-common`): `OneUiAppBase`(`DaliApplication` 상속), 화면 갱신 병합(`ScheduleRefresh()`)과 포커스 복원. UI 앱만 링크합니다.
  - `action-view` · `view-gen`: 21개 UI 앱이 함께 쓰는 `Common_View` 3종 프로바이더(`AnnotatedViewProvider`)와 생성 코드 `ImplView`
  - `service-common`: `ServiceAppBase`(`service_app_main` C++ 래퍼, 유휴 자동 종료), Option A `rpc-port` 플러그인 브리지 서버(`PluginBridgeServer`)
  - `plugin-common`: 플러그인 `.so` C ABI 래퍼, Option A `rpc-port` 플러그인 브리지 클라이언트(`ForwardPluginAction`)
- **Dual-TPK FG/BG 분리**: `allowedBackground: true` 액션(107개)은 `<pkgid>.service`가 전담하여 UI 프로세스 기동 없이 백그라운드 응답합니다.
- **tizen-core 서브 스레드 TIDL**: UI는 `tidl-worker`, Service는 `ipc-worker` 스레드에서 Stub을 생성·`Listen`·해제하고(플러그인 브리지는 별도 `bridge-worker`), UI 갱신은 `PostToUi()`로 메인 루프에 위임합니다.
- **SMACK 안전 Plugin IPC**: `tizen-action-plugin-launcher`(`SmackProcessLabel=System`)에서 샌드박스 내 `state.db`를 직접 열지 않고 `rpc-port` 포트(`dali.plugin.bridge`)로 `<pkgid>.service`에 위임합니다. 브리지는 uid와 커널이 기록한 SMACK 라벨(`SO_PEERSEC`)로 launcher만 허용합니다.
- **유휴 자동 종료**: Service는 활동이 60초 동안 없으면 스스로 종료하고, 다음 요청이 오면 AMD가 다시 기동합니다. `autoDispose` 액션으로 기동된 경우에는 플랫폼이 약 30초 뒤 먼저 종료할 수 있습니다.

상세 설계는 [아키텍처 문서](docs/architecture.md)를 참고하세요.

---

## 3. 전체 25개 패키지 + 카탈로그 RPK 표

| Wave | 패키지 ID | 포맷 | 구성 | TIDL (FG/BG) | Plugin | AppCtrl | `Common_View` |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: |
| W0 | `org.tizen.action-catalog` | RPK | 카탈로그 | — | — | — | — |
| W2 | `org.tizen.settings` | TPK | UI + SVC | 2 / 6 | 13 | 1 | 3 |
| W2 | `org.tizen.calendar` | TPK | UI + SVC | 0 / 4 | 0 | 0 | 3 |
| W2 | `org.tizen.reminder` | TPK | UI + SVC | 0 / 4 | 0 | 0 | 3 |
| W2 | `org.tizen.photo` | TPK | UI + SVC | 8 / 4 | 2 | 0 | 3 |
| W2 | `org.tizen.health` | TPK | UI + SVC | 2 / 1 | 0 | 0 | 3 |
| W3 | `org.tizen.music` | TPK | UI + SVC | 4 / 22 | 0 | 0 | 3 |
| W3 | `org.tizen.video` | TPK | UI + SVC | 7 / 8 | 4 | 0 | 3 |
| W3 | `org.tizen.broadcast` | TPK | UI + SVC | 13 / 18 | 17 | 0 | 3 |
| W3 | `org.tizen.art` | TPK | UI + SVC | 3 / 3 | 1 | 0 | 3 |
| W3 | `org.tizen.camera` | TPK | UI + SVC | 2 / 1 | 0 | 0 | 3 |
| W4 | `org.tizen.iot` | TPK | UI + SVC | 5 / 10 | 0 | 0 | 3 |
| W4 | `org.tizen.gaming` | TPK | UI + SVC | 3 / 11 | 0 | 0 | 3 |
| W4 | `org.tizen.multiview` | TPK | UI + SVC | 11 / 3 | 0 | 0 | 3 |
| W4 | `org.tizen.browser` | TPK | UI + SVC | 12 / 1 | 0 | 0 | 3 |
| W4 | `org.tizen.screenshare` | TPK | UI | 3 / 0 | 0 | 0 | 3 |
| W5 | `org.tizen.system` | TPK | UI + SVC | 5 / 1 | 12 | 0 | 3 |
| W5 | `org.tizen.appaccount` | TPK | UI + SVC | 1 / 3 | 0 | 0 | 3 |
| W5 | `org.tizen.profile` | TPK | UI + SVC | 1 / 3 | 0 | 0 | 3 |
| W5 | `org.tizen.context` | TPK | SVC | 0 / 4 | 4 | 0 | 0 |
| W5 | `org.tizen.home` | TPK | UI | 2 / 0 | 0 | 0 | 3 |
| W5 | `org.tizen.presentation` | TPK | UI | 1 / 0 | 0 | 0 | 3 |
| W5 | `org.tizen.securitycenter` | TPK | UI | 0 / 0 | 0 | 6 | 3 |
| W5 | `org.tizen.plugin.app` | RPK | Plugin | — | 11 | 0 | 0 |
| W5 | `org.tizen.plugin.control` | RPK | Plugin | — | 2 | 0 | 0 |
| W5 | `org.tizen.plugin.screen` | RPK | Plugin | — | 1 | 0 | 0 |

패키지별 전체 액션 목록은 [전체 앱·플러그인 카탈로그](docs/apps-catalog.md)를 참고하세요.

---

## 4. 빌드 · 서명 · 배포 · 검증 절차

```bash
# 1. 카탈로그 RPK 패키징
python3 scripts/package_catalog_rpk.py --output /path/to/org.tizen.action-catalog.rpk

# 2. x86_64 오버레이 sysroot 기반 슈퍼빌드 (-std=c++17 -Wall -Wextra -Werror)
cmake -S . -B /path/to/build-x86_64 \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -DBUILD_TIZEN_APPS=ON -DBUILD_TESTING=OFF -G Ninja
cmake --build /path/to/build-x86_64 -j$(nproc)

# 3. GTest 전체 빌드 (32개 스위트)
cmake -S . -B /path/to/build-tests \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_x86_64.cmake \
  -DBUILD_TIZEN_APPS=OFF -DBUILD_TESTING=ON \
  -DACTION_COMMON_WITH_DALI=OFF -DPLUGIN_COMMON_WITH_TIZEN=OFF \
  -DSERVICE_COMMON_WITH_TIZEN=OFF -G Ninja
cmake --build /path/to/build-tests -j$(nproc)

# 4. 서명(전체 25개 + 카탈로그, 패키지별 최저 레벨) 및 tizen-ornn 설치
#    인증서 비밀번호 파일은 docs/build-and-packaging.md 4장 참고
python3 scripts/package_all.py --build-dir /path/to/build-x86_64 --arch x86_64 --out-dir dist/x86_64
sdb -s 127.0.0.1:44097 install dist/x86_64/<pkgid>.tpk

# 5. armv7l: 오버레이 sysroot → 크로스 빌드 → 서명 → 산출물 검증
python3 scripts/build_sysroot_overlay.py --arch armv7l --rpm-dir /path/to/rpms --tree /path/to/tizen-action-BUILDROOT
cmake -S . -B /path/to/build-armv7l \
  -DCMAKE_TOOLCHAIN_FILE=cmake/tizen_armv7l.cmake \
  -DBUILD_TIZEN_APPS=ON -DBUILD_TESTING=OFF -G Ninja
cmake --build /path/to/build-armv7l -j$(nproc)
python3 scripts/package_all.py --build-dir /path/to/build-armv7l --arch armv7l --out-dir dist/armv7l
python3 scripts/verify_artifacts.py --dist-dir dist/armv7l --arch armv7l
```

상세 절차는 [빌드·패키징 가이드](docs/build-and-packaging.md)를 참고하세요.

---

## 5. 문서 및 검증 보고서

- **기술 문서**:
  - [아키텍처 설계](docs/architecture.md)
  - [빌드·서명·패키징 가이드](docs/build-and-packaging.md)
  - [전체 25개 패키지·액션 카탈로그](docs/apps-catalog.md)
  - [앱별 가이드 및 스크린샷 (25개 패키지)](docs/apps/README.md) (`docs/apps/*.md` + `docs/apps/images/*.png`)
  - [Composite Actions 샘플 가이드](docs/composite-actions-guide.md) (`composite-rpk/`, `Tv_Tizen.Action.Composite_*` 3종)
- **사전 빌드 패키지**:
  - `packages/x86_64/` (27개: TPK 22 + Plugin RPK 3 + 카탈로그 RPK 1 + Composite RPK 1)
  - `packages/armv7l/` (27개: TPK 22 + Plugin RPK 3 + 카탈로그 RPK 1 + Composite RPK 1)
- **검증 보고서**:
  - [최종 전수 검증 요약 (Wave 0~5)](verification/final-summary.md)
  - [Aurum UI 자동화 및 구조화 `dlog` 검증 보고서](verification/aurum-ui-and-log-verification.md)
  - [`org.tizen.<name>` ID 전환 및 `armv7l` 서명 패키징 검증 보고서](verification/armv7l-and-id-rename.md)
  - [Opus 코드 리뷰 · tizen-core 서브 스레드 TIDL 검증 보고서](verification/opus-review-and-tizen-core.md)
  - [Wave 0 검증 보고서](verification/wave0.md) · [Wave 1](verification/wave1.md) · [Wave 2](verification/wave2.md) · [Wave 3](verification/wave3.md) · [Wave 4](verification/wave4.md) · [Wave 5](verification/wave5.md)
