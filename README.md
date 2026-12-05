# th06ds | 동방홍마향 Nintendo DS 포트

한국어 · [English](docs/README.en.md) · [日本語](docs/README.ja.md) · [简体中文](docs/README.zh-CN.md)

th06ds는 [GensokyoClub/th06](https://github.com/GensokyoClub/th06) 역공학 프로젝트를 바탕으로 한 《동방홍마향 ~ the Embodiment of Scarlet Devil.》의 Nintendo DS 포트입니다. 위 화면에는 게임이 표시되고, 아래 터치 화면에서는 조작법과 실시간 상태를 확인하고 집중, 일시정지, 음소거를 조작할 수 있습니다.

일반 게임, 엑스트라, 연습, 리플레이, 뮤직룸을 지원합니다. 뮤직룸은 변환한 음악을 재생하고 일본어 곡명과 해설을 표시합니다. 게임을 빌드하려면 보유한 PC판 동방홍마향 설치 파일이 필요합니다.

| 타이틀 | 스테이지 1 | 뮤직룸 |
| --- | --- | --- |
| ![melonDS 타이틀 화면](docs/images/th06ds_title.png) | ![melonDS 스테이지 1 플레이 화면](docs/images/th06ds_gameplay.png) | ![melonDS에서 곡을 재생 중인 뮤직룸](docs/images/th06ds_music_room.png) |

## Windows 원클릭 빌드 마법사

1. [GitHub Releases](https://github.com/jeong-jimin-github/NDS_TH06/releases)에서 `TH06DS-Build-Wizard-win-x64.zip`을 받아 전체 압축을 풉니다.
2. `TH06DS-Build-Wizard.exe`를 실행합니다. **TH06 원본 폴더**와 **ROM 저장 폴더**를 선택합니다. 원본 폴더 칸에는 게임 실행 파일의 경로를 직접 입력할 수도 있습니다.
3. **ROM 빌드**를 누릅니다. 완료되면 출력 폴더에 `th06ds.nds`와 빌드 로그가 생성됩니다. melonDS에서 `th06ds.nds`를 엽니다.

마법사에는 devkitPro, 변환 도구, 일본어 대체 글꼴, Opus/Ogg 디코더가 포함되어 있습니다. 압축을 푼 뒤에는 오프라인에서도 빌드할 수 있습니다. [도구와 라이선스](docs/WINDOWS-TOOLCHAIN.md)

- **디스크판**은 `MD/IN/TL/CM/ST/ED` 데이터 아카이브가 있는 설치 폴더를 선택합니다. 음악을 포함하려면 `bgm/th06_NN.wav` 파일을 `bgm` 폴더에 둡니다.
- **Steam Classic**은 Steam에서 **관리 → 로컬 파일 보기**를 열고 `th06c.exe`가 있는 폴더를 선택합니다. 마법사는 PKGL 아카이브와 DDS 이미지, Opus/Ogg 음악을 변환합니다. [Steam Classic](https://store.steampowered.com/app/4924840/)
- GitHub Releases의 `th06ds-no-assets.nds`는 소스 코드의 컴파일을 확인하는 ROM입니다. 플레이용 `th06ds.nds`는 마법사에서 만듭니다.

## 조작

| 입력 | 동작 |
| --- | --- |
| 방향키 | 이동 및 메뉴 선택 |
| A / Y | 샷 및 확인 |
| B / X | 봄 및 뒤로 |
| R | 집중 이동 |
| L | 대화 넘기기 |
| START | 메뉴 확인 |
| 아래 터치 화면 | 봄, 집중 고정, 일시정지, 음소거 |

메인 메뉴에서 B를 누르면 종료 항목으로 이동합니다. A를 눌러 종료 확인 화면을 엽니다. Options에서 아래 터치 화면의 음소거와 같은 설정을 바꿀 수 있습니다.

뮤직룸에서는 위·아래로 곡을 고르고 A를 눌러 재생합니다. 좌·우로 해설 페이지를 넘기고 B로 돌아갑니다. 엑스트라는 게임을 클리어한 뒤 열립니다.

## 개발 및 데이터

수동 빌드 방법은 [영어 README의 Manual build](docs/README.en.md#manual-build), 포트의 구현 상태와 측정값은 [개발 현황](docs/STATUS.md)에 있습니다. GitHub Actions는 소스 푸시마다 Windows 마법사 ZIP과 데이터 없는 검증용 ROM을 빌드합니다.

원본 게임 데이터의 저작권은 ZUN에게 있습니다. 저장소에서 제공하는 변환 도구는 사용자가 보유한 설치본에서 데이터를 읽습니다. 변환한 `nitrofiles/`와 원본 데이터가 포함된 ROM은 배포하지 마세요.
