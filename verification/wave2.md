# Wave 2 검증 리포트 — 핵심 One UI 실앱 고도화 (5개 앱)

- **작성일**: 2026-12-20
- **대상 레포**: `dali-action-provider` (branch `main`, 기준 커밋 `4d90da5`)
- **검증 환경**: `tizen-ornn` headed VM (`127.0.0.1:44097`, `x86_64`, `1024x768`, `gl=on`, Tizen 11)
- **컴파일러 기준**: `-std=c++17 -Wall -Wextra -Werror` (**전 앱 경고 0건, 오류 0건**)
- **생성 코드 정책**: `gen/` (`actionc`) 수동 편집 없음, `src/{model,ui,provider,service,plugin}/` 구조 유지

---

## 1. Wave 2 커밋 스택 (로컬, 원격 푸시 없음)

| 순서 | 커밋 SHA | 앱 / 범위 | 요약 |
| :-: | :--- | :--- | :--- |
| 1 | `8a98bc8` | `org.tizen.dali.settings` | 좌측 카테고리 Navigation Rail, 실시간 검색, General 항목 추가 및 DB 마이그레이션, 빠른 제어 버튼, EN/KO 리소스, `g_idle_add` 안전 갱신 |
| 2 | `dac123e` | `org.tizen.dali.calendar` | SQLite WAL `calendar_events` CRUD, ISO-8601 검증, 기본 10분 알람/빈 알람 구분, 반복 일정 확장 및 단일 회차 제외, 월간 `GridLayout` + Agenda 분할 뷰 |
| 3 | `d17398f` | `org.tizen.dali.reminder` | SQLite WAL `reminders` CRUD, `DueDate` 검증, `State` 생략 시 미완료 필터, 필터 사이드바(`Today`/`Scheduled`/`Completed`/`All`), `CheckBox` 완료 토글, 우선순위 배지 |
| 4 | `764330f` | `org.tizen.dali.photo` | SQLite WAL `photos`/`memories`/`phone_devices` 모델, FG 8 + BG 4 TIDL + Storage Share Plugin `.so` 2종(`dali.plugin.bridge`), 탭형 Gallery UI 및 상세 뷰어 |
| 5 | `94ab9a7` | `org.tizen.dali.health` | SQLite WAL `daily_metrics`/`workout_sessions` 모델, `GetSummary` BG + `StartWorkout`/`StopWorkout` FG, KPI `ProgressBar` 타일 + **`ChartView` BAR/LINE 차트**, 운동 세션 카드 |

---

## 2. 앱별 검증 결과 매트릭스

| 앱 (`pkgid`) | 서명 프로파일 | GTest | TIDL E2E (FG / BG) | Plugin / AppCtrl | `Common_View` | 네거티브 TC | UI↔Service↔Plugin 동기화 | `dlog` E/F | 스크린샷 |
| :--- | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| `org.tizen.dali.settings` | `platform` | **2/2 PASS** | **2/2 / 6/6** | **13/13 / 1/1** | **3/3** | **4/4 PASS** (`ConnectMissing`, `SetValueRange`, `GetMissing`, `ViewMissing`) | PASS (`inotify` 실시간 갱신, BG 시 UI 미실행) | **0건** | [w2_settings.png](wave2/w2_settings.png) |
| `org.tizen.dali.calendar` | `platform` | **2/2 PASS** | **0/0 / 4/4** | — | **3/3** | **3/3 PASS** (`AddEvent` 잘못된 날짜, `DeleteEvent` 미존재 ID, `ViewMissing`) | PASS (`BG AddEvent` → UI **1 ms** 갱신, BG 시 UI 미실행) | **0건** | [w2_calendar.png](wave2/w2_calendar.png) |
| `org.tizen.dali.reminder` | `platform` | **1/1 PASS** | **0/0 / 4/4** | — | **3/3** | **3/3 PASS** (`Add` 잘못된 `DueDate`, `Delete` 미존재 ID, `ViewMissing`) | PASS (`BG Add` → UI **1 ms** 갱신, BG 시 UI 미실행) | **0건** | [w2_reminder.png](wave2/w2_reminder.png) |
| `org.tizen.dali.photo` | `partner` | **1/1 PASS** | **8/8 / 4/4** | **2/2 / —** (`4` 시나리오) | **3/3** | **4/4 PASS** (`AddPhoto` 잘못된 source, `StopSlideshow` 유휴, `DeletePhoto` 스키마, `ViewMissing`) | PASS (`BG AddPhoto` + `Plugin OpenPhoneStorage` + UI 뷰어 반영) | **0건** | [w2_photo.png](wave2/w2_photo.png) |
| `org.tizen.dali.health` | `partner` | **1/1 PASS** | **2/2 / 1/1** | — | **3/3** | **3/3 PASS** (`StopWorkout` 유휴 `not-running`, `StartWorkout` 잘못된 difficulty, `ViewMissing`) | PASS (`FG StartWorkout`/`StopWorkout` → UI **2 ms** 갱신) | **0건** | [w2_health.png](wave2/w2_health.png) |

---

## 3. 단위 테스트 전체 집계 (9개 스위트, **20/20 PASS**)

| 스위트 | 통과 / 전체 | 소요 시간 |
| :--- | :---: | :---: |
| `shared/oneui-dali` (`oneui-dali-tests`) | 4 / 4 | 0 ms |
| `shared/action-common` (`action-common-tests`) | 3 / 3 | 93 ms |
| `shared/service-common` (`service-common-tests`) | 3 / 3 | 23 ms |
| `shared/plugin-common` (`plugin-common-tests`) | 3 / 3 | 0 ms |
| `apps/settings` (`settings-domain-tests`) | 2 / 2 | 16 ms |
| `apps/calendar` (`calendar-domain-tests`) | 2 / 2 | 17 ms |
| `apps/reminder` (`reminder-domain-tests`) | 1 / 1 | 8 ms |
| `apps/photo` (`photo-domain-tests`) | 1 / 1 | 11 ms |
| `apps/health` (`health-domain-tests`) | 1 / 1 | 9 ms |
| **합계** | **20 / 20 PASS** | **177 ms** |

---

## 4. 검증 중 발견 및 해결한 주요 계약/UI 이슈

1. **`Settings` 좌측 내비게이션 버튼 수직 클리핑**: `StackLayout` 패딩 내부에 고정 높이 `44px`로 배치된 `TextButton` 텍스트가 잘리는 문제를 `TextButton` 직접 배치(`height=46px`, `VerticalAlignment=CENTER`, `padding=14,8`)로 해결하고, `ActivePage` `"all"`/`"home"` 매핑을 추가함.
2. **`Calendar` `Recurrence.Frequency` 대소문자 스키마 불일치**: `action-tool invoke` 실호출에서 `"DAILY"`가 `invalid-provider-reply`로 거부됨을 확인. `Tizen.Entity.CalendarRecurrence` 스키마(`daily`/`weekly`/`monthly`/`yearly`)에 맞춰 시드·저장·직렬화 및 기존 DB 마이그레이션(`UPDATE ... lower(recur_freq)`)을 반영하여 `BG1 Search` 통과 확인.
3. **`Reminder` `Repeat.TimeRepeat` 열거형 사전 정합성 반영**: 스키마 조회 결과(`EveryWeek` 등)에 맞춰 `"WEEKLY"` 시드를 `"EveryWeek"`로 교정함.
4. **기존 기본 앱과의 라우팅 경합 확인**: `tizen-ornn` 이미지의 `org.tizen.calendar` / `org.tizen.reminder`가 동일 액션을 제공하므로, `action-tool invoke` 시 `params.appid`를 `org.tizen.dali.calendar.service` / `org.tizen.dali.reminder.service`로 명시하여 테스트함.
5. **`Photo` Agent 참조(`ref`) 체이닝 검증**: `action-tool invoke`의 `StartSlideshow`·`PlayMemory`·`DeletePhoto`는 `Search`/`GetMemories`가 반환한 불투명 `ref` 문자열(`PlayMemory`는 소문자 `"ref"`)을 요구하므로 실제 체이닝 호출로 12/12 액션을 모두 검증함.
6. **`Health` `-Werror=format-truncation` 수정**: `TodayDateString()` 버퍼를 `16` → `64` 바이트로 확장해 `-Wall -Wextra -Werror` 경고 0건을 유지함.

---

## 5. 스크린샷 (`1024x768`, `winfo -dump_screen`)

- **Settings**: `verification/wave2/w2_settings.png` (65,584 B) — 좌측 Navigation Rail, Bluetooth 스위치(`Samsung Soundbar Q990` ON), Sound Output 빠른 전환, Display & Accessibility 카드
- **Calendar**: `verification/wave2/w2_calendar.png` (68,307 B) — 2026년 12월 7컬럼 `GridLayout` 달력(색상 도트), Agenda 분할 뷰(`Live BG Sync Event` 실시간 반영)
- **Reminder**: `verification/wave2/w2_reminder.png` (71,643 B) — 필터 사이드바(`Today`/`Scheduled`/`Completed`/`All` 건수), `CheckBox` 완료 토글, `HIGH`/`MED`/`LOW` 배지, 실시간 동기화 항목
- **Photo**: `verification/wave2/w2_photo.png` (75,417 B) — `Photos`/`Albums`/`Memories`/`Phone Share` 탭, 3컬럼 `GridLayout` 썸네일 카드, 우측 상세 뷰어 & Slideshow/Art Mode/AI Edit 버튼
- **Health**: `verification/wave2/w2_health.png` (63,756 B) — KPI `ProgressBar` 타일 4종, `ChartView` **`BAR`**(주간 걸음 수) & **`LINE`**(심박수 추이), 활성 운동 세션 카드(`ACTIVE: HIIT Cardio Burn` + `Stop Workout`)

---

## 6. 정리 상태 및 미검증 항목

- **게스트 `/tmp` 정리**: `w2_*.png`, `e2e_*.sh`, `dlog.txt` 전량 삭제 완료 (`TARGET_TMP_CLEAN`).
- **`tizen-ornn` VM 상태**: 실행 유지 (`127.0.0.1:44097`).
- **미검증 항목 (차기 Wave / 수동 확인)**:
  - 실제 물리 터치/마우스 클릭 제스처 시나리오(검색 입력·월 이동·CheckBox 클릭·탭 전환은 코드 연결 완료, E2E는 `action-tool` 및 시각 캡처 기준).
  - `ko_KR` 런타임 언어 전환 상태의 스크린샷(`OneUiStrings` 단위 테스트 및 `Settings`의 언어 토글 구현 완료).
  - `Photo_DeletePhoto` 미존재 ID 네거티브는 `action-tool` 스키마 검증 단계에서 먼저 차단됨(도메인 로직 자체는 `photo-domain-tests` GTest로 검증 완료).
