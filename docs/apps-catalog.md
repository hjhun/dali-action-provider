# 전체 패키지 및 액션 카탈로그 (25개 패키지 + 카탈로그 RPK)

본 문서는 저장소의 실제 `tizen-manifest.xml.in`과 `.action` 스키마 파일로부터 추출한 전체 25개 패키지의 정확한 액션·플러그인·`AppControl`·`Common_View`·UI 구성 요약입니다.

## 합계 요약

| 항목 | 수량 | 비고 |
| :--- | :---: | :--- |
| 전체 패키지 | **25** | TPK 22개(Dual 17 + UI 전용 4 + Service 전용 1) + Plugin RPK 3개 |
| 카탈로그 RPK | **1** | `org.tizen.action-framework.default-actions.w0` (`#366301`) |
| 도메인 TIDL | **192** | FG `85`개 + BG `107`개 |
| Plugin (`.so`) | **67** | TPK 동봉 `53`개 + 독립 RPK `14`개 |
| `appControl` | **7** | `Settings` `1`개 + `SecurityCenter` `6`개 |
| `Common_View` 3종 | **63** | `21`개 UI 앱 × `3`종 (`context` 제외) |
| **총 노출 엔트리** | **329** | 고유 계약 `269`건 (`192 + 67 + 7 + 3`) |

---

## 패키지별 요약 표

| Wave | 패키지 ID | 포맷 | 구성 | TIDL (FG/BG) | Plugin | AppCtrl | `Common_View` | UI / 기능 설명 |
| :---: | :--- | :---: | :---: | :---: | :---: | :---: | :---: | :--- |
| W2 | `org.tizen.dali.calendar` | TPK | UI + SVC | 0 / 4 | 0 | 0 | 3 | **Light One UI** — 월간/일간 일정 캘린더 및 일정 CRUD |
| W2 | `org.tizen.dali.health` | TPK | UI + SVC | 2 / 1 | 0 | 0 | 3 | **Light One UI** — ChartView 기반 건강 대시보드 및 운동 세션 기록 |
| W2 | `org.tizen.dali.photo` | TPK | UI + SVC | 8 / 4 | 2 | 0 | 3 | **Light One UI** — 갤러리 앨범/사진 그리드, 슬라이드쇼 및 Phone IPC 연동 |
| W2 | `org.tizen.dali.reminder` | TPK | UI + SVC | 0 / 4 | 0 | 0 | 3 | **Light One UI** — 할 일/미리 알림 목록 및 완료/생성/삭제 |
| W2 | `org.tizen.dali.settings` | TPK | UI + SVC | 2 / 6 | 13 | 1 | 3 | **Light One UI** — 설정 카테고리, Display/Sound/Network/Bluetooth/Accessibility 제어 및 13개 플러그인 |
| W3 | `org.tizen.dali.art` | TPK | UI + SVC | 3 / 3 | 1 | 0 | 3 | **Light One UI** — The Frame 아트 스토어, 매트/프레임 제어 및 `Art_Search` IPC |
| W3 | `org.tizen.dali.broadcast` | TPK | UI + SVC | 13 / 18 | 17 | 0 | 3 | **Dark One UI** — Live TV, EPG 편성표, PVR 예약 녹화, 선호 채널 및 17개 플러그인 |
| W3 | `org.tizen.dali.camera` | TPK | UI + SVC | 2 / 1 | 0 | 0 | 3 | **Dark One UI** — 뷰파인더, AI 분석 및 촬영 상태 관리 |
| W3 | `org.tizen.dali.music` | TPK | UI + SVC | 4 / 22 | 0 | 0 | 3 | **Dark One UI** — 음악 플레이어, 대기열, 플레이리스트 및 팟캐스트 관리 |
| W3 | `org.tizen.dali.video` | TPK | UI + SVC | 7 / 8 | 4 | 0 | 3 | **Dark One UI** — 비디오 플레이어, 시리즈/시청목록 및 4개 플러그인 |
| W4 | `org.tizen.dali.browser` | TPK | UI + SVC | 12 / 1 | 0 | 0 | 3 | **Light One UI** — Samsung Internet 탭 스트립, 주소창, 미디어 바, 북마크/히스토리 |
| W4 | `org.tizen.dali.gaming` | TPK | UI + SVC | 3 / 11 | 0 | 0 | 3 | **Dark One UI** — Gaming Hub, Game Bar(FPS/레이턴시/VRR), 콘솔·클라우드 구독 |
| W4 | `org.tizen.dali.iot` | TPK | UI + SVC | 5 / 10 | 0 | 0 | 3 | **Light One UI** — SmartThings 위치/방 사이드바, 씬 바 및 6종 디바이스 카드 |
| W4 | `org.tizen.dali.multiview` | TPK | UI + SVC | 11 / 3 | 0 | 0 | 3 | **Dark One UI** — Split/PIP 시각 프리뷰, 사운드 포커스 및 풀스크린 가드 |
| W4 | `org.tizen.dali.screenshare` | TPK | UI | 3 / 0 | 0 | 0 | 3 | **Dark One UI** — Smart View 미러링/캐스트 소스 및 고대비 진행 바 |
| W5 | `org.tizen.dali.appaccount` | TPK | UI + SVC | 1 / 3 | 0 | 0 | 3 | **Light One UI** — Samsung Account 헤더, 4개 프로필 전환 그리드 및 구독 플랜 목록 |
| W5 | `org.tizen.dali.context` | TPK | SVC | 0 / 4 | 4 | 0 | 0 | **Service 전용** — ContextEngine 카탈로그/이력/민감 컨텍스트/날씨 서비스 + 4개 플러그인 |
| W5 | `org.tizen.dali.home` | TPK | UI | 2 / 0 | 0 | 0 | 3 | **Dark One UI** — Home / Media / Live / Apps 런처 탭 및 빠른 위젯 그리드 |
| W5 | `org.tizen.dali.presentation` | TPK | UI | 1 / 0 | 0 | 0 | 3 | **Dark One UI** — 어시스턴트 넛지 오버레이 카드, 액션 칩 및 최근 넛지 이력 |
| W5 | `org.tizen.dali.profile` | TPK | UI + SVC | 1 / 3 | 0 | 0 | 3 | **Light One UI** — 활성 프로필 히어로 카드, Family/Kids/Guest 카드 및 화면 라우팅 |
| W5 | `org.tizen.dali.securitycenter` | TPK | UI | 0 / 0 | 0 | 6 | 3 | **Light One UI** — Samsung Knox 보안 상태, 카메라/마이크 권한 스위치, EDP/백서/버그바운티 |
| W5 | `org.tizen.dali.system` | TPK | UI + SVC | 5 / 1 | 12 | 0 | 3 | **Light/Dark Hero** — Master/BT/WiFi/AV Receiver/USB 볼륨 믹서, 고대비 바 미터 및 12개 플러그인 |
| W5 | `org.tizen.dali.plugin.app` | RPK | RPK | 0 / 0 | 11 | 0 | 0 | **Plugin RPK** — 안전 앱 조회/스토어/실행/종료(시스템 데몬 보호 가드 포함) |
| W5 | `org.tizen.dali.plugin.control` | RPK | RPK | 0 / 0 | 2 | 0 | 0 | **Plugin RPK** — 안전 시뮬레이션 전용 전원 제어(`PowerOn`/`PowerOff`) |
| W5 | `org.tizen.dali.plugin.screen` | RPK | RPK | 0 / 0 | 1 | 0 | 0 | **Plugin RPK** — 구조화된 화면 분석 결과(`content_type`, `description`, `error`) |

---

## 패키지별 상세 액션 목록

### `org.tizen.dali.calendar` (W2 · TPK)
- **구성**: Light One UI — 월간/일간 일정 캘린더 및 일정 CRUD
- **BG TIDL (4)**: `AddEvent`, `DeleteEvent`, `Search`, `UpdateEvent`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.health` (W2 · TPK)
- **구성**: Light One UI — ChartView 기반 건강 대시보드 및 운동 세션 기록
- **FG TIDL (2)**: `StartWorkout`, `StopWorkout`
- **BG TIDL (1)**: `GetSummary`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.photo` (W2 · TPK)
- **구성**: Light One UI — 갤러리 앨범/사진 그리드, 슬라이드쇼 및 Phone IPC 연동
- **FG TIDL (8)**: `GetCurrent`, `PlayMemory`, `Show`, `StartSlideshow`, `StopSlideshow`, `ShowInArtMode`, `Open`, `OpenInGenerativePhoto`
- **BG TIDL (4)**: `AddPhoto`, `DeletePhoto`, `GetMemories`, `Search`
- **Plugin (2)**: `ListPhoneDevices`, `OpenPhoneStorage`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.reminder` (W2 · TPK)
- **구성**: Light One UI — 할 일/미리 알림 목록 및 완료/생성/삭제
- **BG TIDL (4)**: `Add`, `Delete`, `Search`, `Update`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.settings` (W2 · TPK)
- **구성**: Light One UI — 설정 카테고리, Display/Sound/Network/Bluetooth/Accessibility 제어 및 13개 플러그인
- **FG TIDL (2)**: `OpenBluetoothSpeakerList`, `OpenBluetoothDeviceList`
- **BG TIDL (6)**: `GetPairedBluetoothDevices`, `ScanBluetoothDevices`, `ConnectBluetoothDevice`, `ConnectLastBluetoothSpeakers`, `DisconnectBluetoothDevice`, `UnpairBluetoothDevice`
- **Plugin (13)**: `ConnectBluetoothSpeaker`, `ConnectQSymphony`, `ConnectWifiSpeaker`, `DisconnectBluetoothSpeaker`, `DisconnectQSymphony`, `DisconnectWifiSpeaker`, `GetMagnificationZoom`, `GetPairedBluetoothSpeakers`, `GetValue`, `Open`, `OpenBluetoothSpeakerList`, `Search`, `SetValue`
- **AppControl (1)**: `SetMagnificationZoom`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.art` (W3 · TPK)
- **구성**: Light One UI — The Frame 아트 스토어, 매트/프레임 제어 및 `Art_Search` IPC
- **FG TIDL (3)**: `GetCurrent`, `Show`, `ShowCustom`
- **BG TIDL (3)**: `GetFavorites`, `AddToFavorites`, `RemoveFromFavorites`
- **Plugin (1)**: `Search`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.broadcast` (W3 · TPK)
- **구성**: Dark One UI — Live TV, EPG 편성표, PVR 예약 녹화, 선호 채널 및 17개 플러그인
- **FG TIDL (13)**: `ControlPvr`, `GetCurrentChannel`, `GetCurrentProgram`, `LowerChannel`, `PlayPvrRecording`, `RaiseChannel`, `SetSource`, `StartPvrRecording`, `StartPvrTimeshift`, `StopPvrRecording`, `StopPvrTimeshift`, `TuneChannel`, `TunePreviousChannel`
- **BG TIDL (18)**: `AddChannelToFavoriteList`, `AddReservation`, `CancelReservation`, `CheckChannelInFavoriteList`, `DeleteChannels`, `DeletePvrRecording`, `GetChannelsFromFavoriteList`, `GetCurrentSourceInfo`, `GetDeletedChannels`, `GetFavoriteLists`, `GetPvrRecordings`, `GetReservations`, `GetSourceInfo`, `RemoveChannelFromFavoriteList`, `RestoreAllDeletedChannels`, `RestoreDeletedChannels`, `GetPrograms`, `SearchChannels`
- **Plugin (17)**: `AddChannelToFavoriteList`, `AddReservation`, `CancelReservation`, `CheckChannelInFavoriteList`, `DeleteChannels`, `DeletePvrRecording`, `GetChannelsFromFavoriteList`, `GetDeletedChannels`, `GetFavoriteLists`, `GetPrograms`, `GetPvrRecordings`, `GetReservations`, `PlayPvrRecording`, `RemoveChannelFromFavoriteList`, `RestoreAllDeletedChannels`, `RestoreDeletedChannels`, `SearchChannels`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.camera` (W3 · TPK)
- **구성**: Dark One UI — 뷰파인더, AI 분석 및 촬영 상태 관리
- **FG TIDL (2)**: `TakePhoto`, `AnalyzeView`
- **BG TIDL (1)**: `GetStatus`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.music` (W3 · TPK)
- **구성**: Dark One UI — 음악 플레이어, 대기열, 플레이리스트 및 팟캐스트 관리
- **FG TIDL (4)**: `Play`, `PlayFile`, `SearchAndPlay`, `StartStation`
- **BG TIDL (22)**: `AddToLibrary`, `AddToPlaylist`, `AddToQueue`, `Control`, `GetCurrent`, `GetPlaylistTracks`, `GetPodcastEpisodes`, `GetQueue`, `RemoveFromLibrary`, `RemoveFromPlaylist`, `RemoveFromQueue`, `Search`, `SearchAlbum`, `SearchArtist`, `SearchPlaylist`, `SearchPodcast`, `SearchPodcastEpisode`, `SearchStation`, `SearchTrack`, `SetAffinity`, `SetState`, `GetRecentlyPlayed`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.video` (W3 · TPK)
- **구성**: Dark One UI — 비디오 플레이어, 시리즈/시청목록 및 4개 플러그인
- **FG TIDL (7)**: `Control`, `GetCurrent`, `Play`, `PlayFile`, `SearchAndPlay`, `SetState`, `SetSubtitle`
- **BG TIDL (8)**: `AddToWatchlist`, `GetDetails`, `GetSeriesEpisodes`, `GetWatchlist`, `RemoveFromWatchlist`, `Search`, `SearchContent`, `SearchSeries`
- **Plugin (4)**: `Find`, `ListPrograms`, `Play`, `PlayVideo`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.browser` (W4 · TPK)
- **구성**: Light One UI — Samsung Internet 탭 스트립, 주소창, 미디어 바, 북마크/히스토리
- **FG TIDL (12)**: `ControlMedia`, `ControlTab`, `Exit`, `GetCurrentPage`, `GetMedia`, `GetTabs`, `GoToScreen`, `Navigate`, `OpenPage`, `Search`, `SetScreenOption`, `UpdatePageList`
- **BG TIDL (1)**: `SearchPageList`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.gaming` (W4 · TPK)
- **구성**: Dark One UI — Gaming Hub, Game Bar(FPS/레이턴시/VRR), 콘솔·클라우드 구독
- **FG TIDL (3)**: `CloseGameBar`, `Launch`, `OpenGameBar`
- **BG TIDL (11)**: `CheckGameBarGenreEnable`, `GetBookmarks`, `GetConnectedConsoles`, `GetGameBarGenre`, `GetGameBarGenreOptions`, `GetLastPlayed`, `GetRecentlyPlayed`, `GetSubscriptions`, `SetGameBarGenre`, `AddBookmark`, `RemoveBookmark`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.iot` (W4 · TPK)
- **구성**: Light One UI — SmartThings 위치/방 사이드바, 씬 바 및 6종 디바이스 카드
- **FG TIDL (5)**: `ShowCamera`, `ShowMapView`, `ShowDevices`, `ShowFavorites`, `ShowRoutines`
- **BG TIDL (10)**: `ControlDevice`, `GetDeviceCapabilityStatuses`, `GetDevices`, `GetLocations`, `GetRooms`, `GetScenes`, `GetSupportedCommands`, `RunScene`, `GetSelfLocation`, `GetSelfDevices`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.multiview` (W4 · TPK)
- **구성**: Dark One UI — Split/PIP 시각 프리뷰, 사운드 포커스 및 풀스크린 가드
- **FG TIDL (11)**: `AddApp`, `Close`, `Launch`, `LaunchSplit`, `OpenPip`, `RemoveApp`, `SetFocus`, `SetFullscreen`, `SetPipPosition`, `SetScreenSize`, `SwapPip`
- **BG TIDL (3)**: `GetModeInfo`, `GetRunningApps`, `GetSupportedApps`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.screenshare` (W4 · TPK)
- **구성**: Dark One UI — Smart View 미러링/캐스트 소스 및 고대비 진행 바
- **FG TIDL (3)**: `Control`, `GetStatus`, `Stop`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.appaccount` (W5 · TPK)
- **구성**: Light One UI — Samsung Account 헤더, 4개 프로필 전환 그리드 및 구독 플랜 목록
- **FG TIDL (1)**: `SwitchProfile`
- **BG TIDL (3)**: `Get`, `GetProfiles`, `GetSubscriptionPlans`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.context` (W5 · TPK)
- **구성**: Service 전용 — ContextEngine 카탈로그/이력/민감 컨텍스트/날씨 서비스 + 4개 플러그인
- **BG TIDL (4)**: `GetCatalog`, `GetSensitiveContext`, `GetWeatherForecast`, `GetData`
- **Plugin (4)**: `GetCatalog`, `GetContext`, `GetContextByCount`, `GetContextByTimestamp`

### `org.tizen.dali.home` (W5 · TPK)
- **구성**: Dark One UI — Home / Media / Live / Apps 런처 탭 및 빠른 위젯 그리드
- **FG TIDL (2)**: `GetCurrentPage`, `SwitchPage`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.presentation` (W5 · TPK)
- **구성**: Dark One UI — 어시스턴트 넛지 오버레이 카드, 액션 칩 및 최근 넛지 이력
- **FG TIDL (1)**: `ShowNudge`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.profile` (W5 · TPK)
- **구성**: Light One UI — 활성 프로필 히어로 카드, Family/Kids/Guest 카드 및 화면 라우팅
- **FG TIDL (1)**: `GoToScreen`
- **BG TIDL (3)**: `GetCurrentProfile`, `GetProfiles`, `SwitchProfile`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.securitycenter` (W5 · TPK)
- **구성**: Light One UI — Samsung Knox 보안 상태, 카메라/마이크 권한 스위치, EDP/백서/버그바운티
- **AppControl (6)**: `ChangeCameraPermission`, `ChangeMicrophonePermission`, `ShowBugBounty`, `ShowEDP`, `ShowSecurityStatusOfDevices`, `ShowWhitepaper`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.system` (W5 · TPK)
- **구성**: Light/Dark Hero — Master/BT/WiFi/AV Receiver/USB 볼륨 믹서, 고대비 바 미터 및 12개 플러그인
- **FG TIDL (5)**: `LowerVolume`, `MuteVolume`, `RaiseVolume`, `SetVolume`, `UnmuteVolume`
- **BG TIDL (1)**: `GetVolume`
- **Plugin (12)**: `GetBtSpeakerVolume`, `GetWifiSpeakerVolume`, `LowerBtSpeakerVolume`, `LowerWifiSpeakerVolume`, `MuteBtSpeakerVolume`, `MuteWifiSpeakerVolume`, `RaiseBtSpeakerVolume`, `RaiseWifiSpeakerVolume`, `SetBtSpeakerVolume`, `SetWifiSpeakerVolume`, `UnmuteBtSpeakerVolume`, `UnmuteWifiSpeakerVolume`
- **Common_View (3)**: `FindById`, `GetAnnotatedViews`, `GetFocusedView`

### `org.tizen.dali.plugin.app` (W5 · RPK)
- **구성**: Plugin RPK — 안전 앱 조회/스토어/실행/종료(시스템 데몬 보호 가드 포함)
- **Plugin (11)**: `FindStoreApps`, `Get`, `GetForeground`, `Install`, `Launch`, `LaunchMyContentsUsb`, `LaunchStoreDetail`, `LaunchStoreSettings`, `List`, `ListRunning`, `Terminate`

### `org.tizen.dali.plugin.control` (W5 · RPK)
- **구성**: Plugin RPK — 안전 시뮬레이션 전용 전원 제어(`PowerOn`/`PowerOff`)
- **Plugin (2)**: `PowerOff`, `PowerOn`

### `org.tizen.dali.plugin.screen` (W5 · RPK)
- **구성**: Plugin RPK — 구조화된 화면 분석 결과(`content_type`, `description`, `error`)
- **Plugin (1)**: `Analyze`
