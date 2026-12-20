# 패키지·앱 ID `org.tizen.<name>` 전환 및 `armv7l` 서명 패키징 검증 보고서

- **작성일**: 2026-12-20
- **작업 ID**: T1220-3
- **저장소**: `dali-action-provider` (branch `main`, 원격 푸시 없음)
- **커밋**:
  - `5ec9b77` `refactor(ids): rename all package and app IDs to org.tizen.<name>`
  - `91f6a33` `feat(armv7l): add armv7l rootstrap overlay, toolchain, and signed TPK/RPK packaging`
- **검증 타깃**: `x86_64` — `tizen-ornn` (`127.0.0.1:44097`), `armv7l` — 빌드·서명·ELF·qemu-user 단위 테스트(실기 장치 설치는 수행하지 않음)

---

## 1. ID 전환 (`org.tizen.dali.<name>` → `org.tizen.<name>`)

- 25개 패키지 ID와 앱 ID(UI `<pkgid>`, 서비스 `<pkgid>.service`) 전체에서 `dali.` 세그먼트를 제거했습니다.
  - TPK 22개: appaccount, art, broadcast, browser, calendar, camera, context, gaming, health, home, iot, multiview, music, photo, presentation, profile, reminder, screenshare, securitycenter, settings, system, video
  - Plugin RPK 3개: `org.tizen.plugin.app`, `org.tizen.plugin.control`, `org.tizen.plugin.screen`
- 수정 범위: 매니페스트(`tizen-manifest.xml.in`), C++ 소스·헤더·테스트(`StateStore` 경로, `DALI_TRACE` 앱 ID, 서비스 앱 ID, 플러그인 브리지 대상), TIDL 리소스(`.action`), 패키징·검증 스크립트, 활성 문서.
- `dali.plugin.bridge`(`rpc-port` 포트 이름)는 패키지 ID가 아니므로 유지했습니다.
- `verification/wave0.md` ~ `wave5.md`는 **당시 사용한 ID(`org.tizen.dali.*`)를 그대로 보존**한 이력 문서입니다.
- 잔여 확인: `grep -rIn "org\.tizen\.dali" apps plugins shared scripts cmake docs README.md catalog-rpk CMakeLists.txt` 결과 **0건**입니다(`verify_artifacts.py`의 금지 접두사는 문자열을 분리해 두어 grep에 걸리지 않음).

### 서명 프로파일 주의 (플랫폼 권한 액션)
`org.tizen.<name>` 패키지는 `tizen-action` 파서 플러그인이 패키지 권한 수준을 검사합니다. 매니페스트 권한만으로 `partner`로 자동 판정된 패키지는 설치 시 다음 오류로 거부되었습니다(12개 패키지 실패 재현).

```
Action Tv_Tizen.Action.Art_GetCurrent requires platform privilege level to provide,
but package org.tizen.art (appid: org.tizen.art) is partner
```

따라서 `scripts/package_all.py`의 기본 서명 프로파일은 `action-provider-test-platform`입니다(Wave 0~5와 동일 기준). 플랫폼 프로파일로 재서명한 25개 패키지는 모두 설치되었습니다.

---

## 2. `x86_64` 검증 결과

| 항목 | 결과 |
| :--- | :--- |
| 컴파일러 옵션 | `-std=c++17 -Wall -Wextra -Werror` (타깃별 적용) — **경고 0건, 오류 0건** |
| GTest | **30개 스위트, 77/77 PASS** (sysroot 동적 링커 + 실제 glib 런타임) |
| `scripts/tests` | 전환 시점 **6/6 PASS**, `armv7l` 작업 후 **20/20 PASS**(신규 14건 포함) |
| 서명·패키징 | `dist/x86_64/` 25개 패키지 + 카탈로그 RPK, `verify_artifacts.py` **26/26 PASS** (ELF 54개 `x86-64`) |
| 이전 설치 정리 | `org.tizen.dali.*` 25개 + 기존 .NET 테스트 TPK 3개(`org.tizen.browser`/`calendar`/`reminder`) `pkgcmd -u` **28/28 `end ok`** |
| 설치 | `pkgcmd -i` **25/25 `end ok`**, `pkgcmd -l` 25개 확인, `org.tizen.dali` 잔존 **0건** |
| Aurum strict | `verify_aurum_ui.py --input-backend auto --apps all` **21/21 PASS** (`DALI_TRACE` 시퀀스, 크래시 0건, 예상 외 `E`/`F` 로그 0건) |
| 타깃 정리 | `/tmp`의 `*.png`, `dlog*`, `e2e*` 잔존 **0건** |

> 설치는 클린 상태(25개 전부 `pkgcmd -u` 후 재설치)에서 수행했으며, strict 검증은 그 직후 실행했습니다. 입력 백엔드는 `/dev/uinput` 부재로 evdev 폴백입니다([기존 보고서](opus-review-and-tizen-core.md)).

---

## 3. `armv7l` 크로스 빌드 환경

| 구성 요소 | 내용 |
| :--- | :--- |
| 기본 rootstrap | `tizen-10.0-device.core` (32비트 ARM, EABI5, softfp) |
| 툴체인 | Tizen Studio `arm-linux-gnueabi-gcc-14.2` (`arm-tizen-linux-gnueabi`, GCC 14.2.0), `cmake/tizen_armv7l.cmake` |
| ABI 일치 | `-march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16 -mthumb`, rootstrap `libc.so.6`와 산출물 모두 ELF Flags `0x5000200, Version5 EABI, soft-float ABI` |
| `--sysroot` | Tizen Studio GCC에 내장된 빌더 호스트 sysroot(`/root/.dibs/...`)는 읽을 수 없으므로 툴체인 파일에서 `--sysroot`를 컴파일·링크 플래그에 명시 |
| 오버레이 | `scripts/build_sysroot_overlay.py --arch armv7l` → `.work/sysroot-armv7l` (Unified reference `armv7l` RPM + 자체 빌드 RPM + `tizen-action` BUILDROOT) |

### 3.1 `agent-cli gbs-run`으로 자체 빌드한 `armv7l` 패키지

`--ccache`는 생략했습니다(Wave 0 교훈). 프로파일은 `profile.tizen`, 참조(reference) 저장소만 사용했습니다.

| 저장소 | 슬롯 | 결과 | 소요 | 비고 |
| :--- | :---: | :--- | :---: | :--- |
| `dali-application` 1.2.5 | 2 | `ok`, `error_count=0`, `%check` 통과 | 104초 | `dali-application`, `app-core-dali-cpp`, `dali-gadget` (+devel) |
| `dali-ui` 3.0.4.11896 | 2 | `ok`, `error_count=0` | 360초 | `dali2/3-ui-foundation`, `dali2/3-ui-components`, `dali3-ui-scene3d` (+devel) |
| `tizen-action` 1.13.1 (`00a7f38`) | 4 | `%check` 23/24 통과, 1건 실패·1건 SKIP, 패키지 RPM 미생성 | 665초 | 실패는 `DefaultEntityKindsTest.CatalogKeepsEntityKindRules` 1건(`x86_64` 빌드와 동일한 기존 실패). `BUILDROOT`의 헤더·`libcapi-appfw-tizen-action.so.1.13.1`·`.pc`를 오버레이에 사용 |

- `dali-ui` 첫 시도는 슬롯 2 로컬 저장소의 `aul-unittests`가 `libaul.so.0`을 함께 제공해 의존성 선택 오류(`have choice for libaul.so.0`)로 실패했습니다. `aul-unittests-0.85.21` RPM 2개만 `tmpdir/T1220-3/held-local-rpms/`로 옮기고 `SHA256SUMS`를 기록한 뒤 빌드했으며, 빌드 후 **원위치로 복원하고 `sha256sum -c` OK**를 확인했습니다. `--clean-repos`는 사용하지 않았습니다.
- 빌드 로그와 매니페스트는 `tmpdir/T1220-3/build-logs/`에 보관했습니다.

### 3.2 `armv7l` 크로스 컴파일·단위 테스트

| 항목 | 결과 |
| :--- | :--- |
| 25개 패키지 크로스 빌드 | `-std=c++17 -Wall -Wextra -Werror` **경고 0건, 오류 0건** (32비트 `size_t`/`int64_t`/`printf` 서식 문제 없음, 소스 수정 불필요) |
| GTest 크로스 빌드 | 30개 스위트 경고 0건 |
| GTest 실행 | `qemu-arm-static` + GBS `armv7l` 체인지루트 glibc/glib 런타임으로 **30개 스위트, 77/77 PASS** |

> `x86_64` 소스는 `armv7l` 작업 중 수정하지 않았으므로 `x86_64` 빌드·GTest 77/77 결과는 그대로 유효합니다.

---

## 4. `armv7l` 서명 산출물 (`dist/armv7l/`)

모든 패키지는 `action-provider-test-platform` 프로파일로 서명했습니다(author + distributor1).

| 패키지 ID | 형식 | ELF 수 | 크기(바이트) | SHA-256(앞 16자) |
| :--- | :---: | :---: | ---: | :--- |
| `org.tizen.action-catalog` | RPK | 0 | 333,820 | `17b015a3e80306a9` |
| `org.tizen.appaccount` | TPK | 2 | 688,779 | `fbd6edf348f2d301` |
| `org.tizen.art` | TPK | 3 | 820,720 | `841e2f8645bfa955` |
| `org.tizen.broadcast` | TPK | 3 | 1,166,502 | `53ecf881a50dbeb8` |
| `org.tizen.browser` | TPK | 2 | 819,916 | `fcf19e97ed28816c` |
| `org.tizen.calendar` | TPK | 2 | 792,162 | `3faab60c03816fe4` |
| `org.tizen.camera` | TPK | 2 | 626,075 | `a1d7f6103818fe1e` |
| `org.tizen.context` | TPK | 2 | 450,434 | `7825b21b826bd44f` |
| `org.tizen.gaming` | TPK | 2 | 789,061 | `b8fb1d6f38595b03` |
| `org.tizen.health` | TPK | 2 | 678,130 | `f034eb1a795cb4d4` |
| `org.tizen.home` | TPK | 1 | 354,421 | `7254e28696d73715` |
| `org.tizen.iot` | TPK | 2 | 864,651 | `4f8f756a121bd8d0` |
| `org.tizen.multiview` | TPK | 2 | 781,879 | `bd87f467e38325b7` |
| `org.tizen.music` | TPK | 2 | 1,106,520 | `028685904c5cbcdb` |
| `org.tizen.photo` | TPK | 3 | 980,124 | `91c1fdaa5a369f90` |
| `org.tizen.plugin.app` | RPK | 1 | 178,815 | `27a1e6481f2e1b10` |
| `org.tizen.plugin.control` | RPK | 1 | 145,340 | `b50aeaa035efc4e5` |
| `org.tizen.plugin.screen` | RPK | 1 | 146,030 | `1f75cd3ef2e72f44` |
| `org.tizen.presentation` | TPK | 1 | 361,221 | `bad4e16042cb1f3e` |
| `org.tizen.profile` | TPK | 2 | 625,183 | `67354d991e8dcc08` |
| `org.tizen.reminder` | TPK | 2 | 709,641 | `3a0e7b5fdccec9e7` |
| `org.tizen.screenshare` | TPK | 1 | 393,396 | `60e2c2dd1333d032` |
| `org.tizen.securitycenter` | TPK | 1 | 288,969 | `c72ef2761fc04437` |
| `org.tizen.settings` | TPK | 6 | 1,374,457 | `9628bcdc4aa50260` |
| `org.tizen.system` | TPK | 4 | 933,666 | `52fc3907d08cbbee` |
| `org.tizen.video` | TPK | 4 | 1,267,768 | `b197131934dce518` |

### 검증 결과 (`scripts/verify_artifacts.py --arch armv7l`)

| 항목 | 결과 |
| :--- | :--- |
| ZIP 무결성·`tizen-manifest.xml`·`author-signature.xml`·`signature1.xml` | **26/26** (서명 파일 52개 확인) |
| ELF 아키텍처 | `bin/`·`lib/`의 ELF **54개 전부** `ELF 32-bit LSB ... ARM, EABI5` (실행 파일 39개 + 공유 라이브러리 15개), Flags `soft-float ABI` 54/54 |
| 매니페스트 ID | `org.tizen.dali.` **0건** |
| 음성 검증 | `dist/x86_64/`를 `--arch armv7l`로 검사하면 **1/26 PASS**로 실패(잘못된 아키텍처 거부 확인) |

`package_tpk.py`·`package_rpk.py`의 `--arch`도 서명 전에 잘못된 ELF 클래스·머신을 거부합니다(단위 테스트 5건).

---

## 5. 미검증 항목 및 제한

- `armv7l` 패키지는 실기 `armv7l` 장치나 에뮬레이터에 설치하지 않았습니다(`tizen-ornn`은 `x86_64`). 서명·ELF 구조·`qemu-user` 단위 테스트까지만 검증했습니다.
- `armv7l` 오버레이는 Unified reference의 `armv7l` RPM(일부 빌드 환경 패키지는 Base reference)과 `tizen-10.0-device.core`의 조합입니다. 링커에 `--allow-shlib-undefined`를 적용해 대상 이미지 전용 전이 의존성은 런타임에 해석됩니다.
- `tizen-action` `armv7l` 라이브러리는 `%check` 1건 실패(기존 `x86_64`와 동일)한 빌드의 `BUILDROOT`를 사용했고, `%check`는 qemu 환경에서 SQLite 오류 로그를 일부 출력했습니다.
- `catalog-rpk`는 아키텍처 독립 리소스 패키지이므로 내용은 같고, 서명을 각각 수행해 `dist/x86_64/`와 `dist/armv7l/`의 파일 해시는 서로 다릅니다.
- `dist/`는 `.gitignore`에 있으며 저장소에 커밋하지 않았습니다. 산출물 해시는 이 문서의 표로 대체합니다.
