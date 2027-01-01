<p align="center"><b>데모 영상:</b> <a href="https://youtu.be/LwQSCOnUaLA">https://youtu.be/LwQSCOnUaLA</a></p>

<p align="center"><a href="README.md">English</a> | <a href="README.fr.md">Français</a> | <a href="README.zh-Hans.md">简体中文</a> | <a href="README.zh-Hant.md">繁體中文</a> | <a href="README.ja.md">日本語</a> | <b>한국어</b></p>

<p align="center"><img src="logos/01.svg" alt="Open Nvmen" width="200"></p>

# Open Nvmen 성령 엔진

Open Nvmen(성령 엔진)은 2D와 3D 게임을 위한 범용 오픈 소스 엔진으로, C++20으로 처음부터 새로 작성했으며 macOS에서는 Swift 호스트를 사용합니다.

## 데모와 테스트 내용

위 영상은 **Resonance**(`samples/resonance`)로, 엔진 전체를 처음으로 길게 시험한 작품입니다. 엔진이 Apple M4 Mac에서 Metal로 실시간 실행하면서 직접 녹화했습니다. 해상도는 2500 x 1406픽셀이고, 프레임 레이트는 분 단위로 초당 22\~48프레임 사이를 오갑니다. **헤드폰을 쓰세요**: 소리가 사방에서 움직입니다. 영상에는 오프닝부터 마지막 음까지 작품 전체가 11분 30초에 걸쳐 담겨 있습니다.

여러분은 물에 잠긴 로마 신전의 폐허에서 거대한 북 여덟 개에 둘러싸여 서 있다가, 열네 번 신전을 떠나 바깥세상으로 나갑니다. 로고와 시스템 글꼴을 제외하면 그림, 모델, 소리 가운데 파일에서 불러오는 것은 하나도 없으며, 모두 계산으로 만들어 냅니다.

| 테스트 항목 | 보고 들을 수 있는 곳 |
|---|---|
| **공간 음향** | 북, 합창, 불, 천둥이 저마다 청취자 주위에 자리를 잡고, 멀수록 늦게 도착하고, 스쳐 지나갈 때 음높이가 휘고, 고개를 돌리면 그에 따라 달라집니다. 신전을 빙 둘러 불꽃이 하나씩 차례로 붙고, 그 소리도 함께 돌아갑니다 |
| **코드로 만든 음악** | 완결된 여덟 악장, 약 12,000개의 큐로 쓴 악보를 합성한 북, 종, 합창, 호른, 현악기로 연주하고 실시간으로 믹싱합니다 |
| **물** | 신전의 수면에 북과 불꽃과 하늘이 비치고, 비와 물방울과 북의 울림이 그 위에 물결을 일으킵니다. 해 질 녘, 한낮, 달밤, 폭풍, 새벽의 탁 트인 바다도 나옵니다 |
| **하늘과 빛** | 밤부터 한낮까지의 해와 달과 구름, 두 번의 새벽, 그리고 95\~330 km 상공에서 접히고 흐르는 오로라 |
| **지형** | 22 km에 걸친 새벽빛의 산, 사막, 초원. 멀수록 단순해지며 4단 캐스케이드 태양 그림자가 드리웁니다 |
| **숲** | 씨앗에서 가지 하나하나 자라난 여덟 종의 나무. 키, 폭, 기울기, 나이가 제각각이며, 아침에는 초록빛, 가을에는 금빛입니다 |
| **불, 폭풍, 우주** | 불꽃, 비, 번개, 그리고 유성과 함께 하늘에서 떨어지는 은하 |
| **파티클** | 글귀와 제목이 불티에서 모여들어 타오르다가 흩날려 사라집니다 |
| **녹화** | 엔진이 재생과 동시에 화면과 소리를 함께 담은 MP4를 직접 기록합니다 |

| | |
|---|---|
| <img src="doc/screenshots/resonance-temple.jpg" width="400" alt="북과 불꽃이 있는 신전"> | <img src="doc/screenshots/resonance-northern-lights.jpg" width="400" alt="어두운 봉우리 위의 오로라"> |
| <img src="doc/screenshots/resonance-forest.jpg" width="400" alt="초록빛 아침의 숲"> | <img src="doc/screenshots/resonance-autumn.jpg" width="400" alt="같은 골짜기의 가을"> |
| <img src="doc/screenshots/resonance-falling-galaxy.jpg" width="400" alt="빗속의 신전 위로 떨어지는 은하와 유성"> | <img src="doc/screenshots/resonance-storm.jpg" width="400" alt="폭풍 치는 바다 위의 번개"> |
| <img src="doc/screenshots/resonance-moonlit-sea.jpg" width="400" alt="달빛 아래의 바다"> | <img src="doc/screenshots/resonance-dawn.jpg" width="400" alt="산 위로 밝아 오는 새벽"> |

검증 상황은 다음과 같습니다. `nvmen.sample.resonance.sound`는 작품 전체를 오디오 장치 없이 렌더링해 음량을 점검하고, 모든 악장이 완결되어 있는지와 소리가 고개의 회전을 따라가는지 확인합니다. 화면은 Metal에서 눈으로 보고 평가했습니다. OpenGL에서는 아직 데모를 확인하지 않았으며, 프로그램 테스트인 `nvmen.sample.resonance.metal`과 `.opengl`도 아직 실행하지 않았습니다. 직접 재생하려면 엔진을 빌드한 뒤 `build/unsigned/Resonance.app`을 여세요.

## Starfarer, 별들 사이의 한 시간

**Starfarer**(`samples/starfarer`)는 우주선 한 척이 실제로 존재하는 73곳을 지나는 한 시간 남짓한 여행을 따라갑니다. 지구를 떠나 여덟 행성을 모두 지나고, 소행성대와 카이퍼대, 오르트 구름을 통과해 다른 항성, 성운, 블랙홀, 우리은하의 중심, 다른 은하들을 거쳐 집으로 돌아와 새로운 새벽을 맞습니다. 장소마다 이름이 화면에 표시되고, 항해 일지가 비행한 날수, 햇수, 광년을 알려 줍니다. 우주선과 항해 일지는 허구입니다. 장면은 영화처럼 구성한 것이며 실제 축척이 아닙니다.

- **카메라**는 영화처럼 움직입니다. 먼 빛의 점에서 시작해 선체 위를 날아 넘고, 구름과 고리를 스치고, 우주선을 돌고, 뒤로 처졌다가 돌아봅니다.
- **우주선**은 Metal에서 광선 추적으로 그립니다. 윤이 나는 외판에 우주선 자신과 행성, 항성, 은하가 비칩니다. `nvmen rays off`로 광선 추적을 끈 모습과 비교할 수 있습니다.
- **음악** 'The Long Light'는 60개 트랙의 오케스트라가 연주합니다. 모든 악기는 연주하는 동안 합성되며, 듣는 사람 주위의 공간에 저마다 자리가 있습니다.
- **효과음**은 움직임에서 계산합니다. 엔진, 바위, 천둥은 속도, 거리, 방향을 따르고, 지나갈 때 음높이가 미끄러지듯 바뀝니다. 실제 우주는 고요하지만, 이것은 영화입니다.

| | |
|---|---|
| <img src="doc/screenshots/starfarer-earth.jpg" width="400" alt="지구 위를 나는 우주선"> | <img src="doc/screenshots/starfarer-asteroids.jpg" width="400" alt="소행성대를 지나며"> |
| <img src="doc/screenshots/starfarer-saturn.jpg" width="400" alt="토성과 고리"> | <img src="doc/screenshots/starfarer-orion.jpg" width="400" alt="오리온성운을 스치며"> |
| <img src="doc/screenshots/starfarer-black-hole.jpg" width="400" alt="블랙홀의 가장자리"> | <img src="doc/screenshots/starfarer-galactic-centre.jpg" width="400" alt="우리은하의 중심"> |
| <img src="doc/screenshots/starfarer-andromeda.jpg" width="400" alt="안드로메다은하"> | <img src="doc/screenshots/starfarer-dawn.jpg" width="400" alt="새로운 새벽"> |

이를 뒷받침하는 테스트: `nvmen.sample.starfarer.metal`과 `.opengl`은 프로그램을 실행하고 여덟 곳에서 멈춰 화면, 음악의 박자, 카메라의 움직임을 확인합니다. `nvmen.sample.starfarer.sound`는 오디오 장치 없이 음악을 렌더링해 측정합니다. 이 테스트들은 통과합니다. 한 시간 전체를 귀로 평가한 사람은 아직 없습니다. OpenGL에서는 광선 추적을 쓰지 않습니다. 직접 재생하려면 엔진을 빌드한 뒤 `build/unsigned/Starfarer.app`을 여세요.

## Jurassic, 1억 5천만 년 전의 해돋이

**Jurassic**(`samples/jurassic`, 신규: 화면은 한 장씩 확인했지만 움직이는 모습은 아직 아무도 보지 않음)은 3분 30초짜리 자연 영화입니다. 실제로 같은 시대, 같은 땅에 살았던 공룡 네 종, 브라키오사우루스, 스테고사우루스, 드리오사우루스, 알로사우루스가 침엽수, 나무고사리, 소철류, 속새가 자란 강가 평원을 지나갑니다. 내려받은 모델이나 녹음은 전혀 없습니다.

- **동물**은 모두 코드로 만듭니다. 뼈, 근육, 비늘 피부, 이빨, 골판까지 계산하고, 걸을 때는 발을 하나씩 땅에 디딥니다. 크기는 화석을 따릅니다.
- **울음소리**도 계산으로 만듭니다. 여치류의 소리는 화석 날개에서 알려진 것입니다. 새소리는 없습니다. 당시에는 새가 아직 거의 없었습니다.
- **음악** 《First Light》는 이 영화를 위해 썼고, Starfarer와 같은 60트랙 오케스트라가 실시간으로 연주합니다. 사냥꾼이 포효할 때 음악은 멎습니다.

| | |
|---|---|
| <img src="doc/screenshots/jurassic-dawn.jpg" width="400" alt="해 뜰 무렵 강 위의 안개"> | <img src="doc/screenshots/jurassic-brachiosaurus.jpg" width="400" alt="아래에서 올려다본 브라키오사우루스"> |
| <img src="doc/screenshots/jurassic-stegosaurus.jpg" width="400" alt="골판을 두른 스테고사우루스"> | <img src="doc/screenshots/jurassic-herd.jpg" width="400" alt="물가의 드리오사우루스"> |
| <img src="doc/screenshots/jurassic-eye.jpg" width="400" alt="알로사우루스의 눈"> | <img src="doc/screenshots/jurassic-roar.jpg" width="400" alt="사냥꾼의 포효"> |
| <img src="doc/screenshots/jurassic-flight.jpg" width="400" alt="강을 따라 달아나는 무리"> | <img src="doc/screenshots/jurassic-morning.jpg" width="400" alt="아침 속으로 걸어가는 거대한 공룡들"> |

이를 뒷받침하는 테스트: `nvmen.sample.jurassic.valley`는 동물의 크기, 디딘 발이 미끄러지지 않는지, 동물끼리 서로 통과하지 않는지, 카메라 경로, 울음소리, 음악을 확인하며, 통과합니다. 화면을 확인하는 `nvmen.sample.jurassic.metal`과 `.opengl`은 아직 실행하지 않았습니다. 직접 재생하려면 엔진을 빌드한 뒤 `build/unsigned/Jurassic.app`을 여세요.

## 엔진 구성

하나의 코드베이스에 다음이 모두 들어 있습니다.

- **두 가지 그래픽스 백엔드**: 하나의 인터페이스 뒤에 있는 Metal과 OpenGL 4.1, 그리고 모든 GPU 화면을 대조하는 기준이 되는 CPU 트레이서.
- **실시간 렌더링**: 텍스처를 입힌 표면의 물리 기반 셰이딩(sRGB를 올바르게 처리한 밉맵과 비등방성 필터링을 적용한 알베도·노멀·ORM·이미시브 맵, ImageIO로 불러오거나 열두 가지 머티리얼은 코드로 계산), 베이크한 하늘을 이용한 이미지 기반 라이팅, 클러스터드 라이트 그리드에 담기는 흑체 색상의 포인트·스폿·사각형·원판 라이트, 부드러운 PCSS 반그림자가 있는 4단 캐스케이드 태양 그림자, 로컬 라이트용 스폿 및 큐브 그림자. Metal과 OpenGL에서 동일합니다([doc/render.md](doc/render.md)).
- **라이트 트레이싱**: 래스터, 하이브리드(트레이싱한 그림자, 반사, 굴절과 1회 바운스 간접광), 완전한 패스 트레이싱. 자체 바운딩 볼륨 계층 구조와 시공간 디노이저를 사용하고, GPU가 지원하면 Metal 하드웨어 레이 트레이싱도 사용합니다. 어떤 3D 씬이든 Metal과 OpenGL에서 `scene.tracing`이나 `light` 명령으로 켤 수 있습니다. 그러면 해와 등불의 부드러운 그림자, 앰비언트 오클루전, 라이트 프로브 캐시를 이용한 1회 바운스 간접광, 반사를 모두 일반 프레임 안에서 디노이징까지 마쳐 그리거나, 씬 전체를 패스 트레이싱한 화면을 얻습니다. `nvmen.light.tracing`은 트레이싱한 그림자, 오클루전, 컬러 블리딩, 반사를 CPU 레퍼런스와 비교하고, GPU 테스트는 두 백엔드를 이 레퍼런스와 비교합니다. 마지막 실행에서 CPU 테스트와 OpenGL 테스트는 통과했고, Metal 테스트는 점검 항목 두 개가 실패했습니다([doc/light.md](doc/light.md)).
- **절차적 월드와 이펙트**: 지형, 바람이 일으키는 파도, 물, 구름, 대기, 우주 씬과 함께 작은 레시피로 계산하는 용암, 파티클, 볼륨, 번개, 아지랑이, 은하 병합. 오로라, 떨어지는 은하, 불꽃, 수면에 동심원을 그리는 비, 씨앗에서 자라는 여덟 종의 나무, 불티에서 모여드는 글귀도 있습니다([doc/effects.md](doc/effects.md)).
- **파티클 시스템**: GPU 스폰과 재활용, 포스 필드(인력점, 소용돌이, 컬 노이즈, 바람 볼륨, 항력), 수명에 따른 색·크기·회전 변화, 소멸 및 충돌 시의 서브 이미터, 평면·구·박스·디스턴스 필드·씬 뎁스와의 충돌, 뎁스 정렬과 셀프 섀도잉을 적용하고 조명을 받는 부드러운 연기, 모션 블러가 들어간 불꽃, 스크린 스페이스 표면을 갖춘 위치 기반 유체, N체 중력과 군집 이동. Metal과 OpenGL 모두에서 동작합니다.
- **물리**: 접촉, 마찰, 슬립을 지원하는 강체, 임의의 볼록 파트로 이루어진 복합 셰이프, 제한·구동·마찰이 있는 콘 트위스트 및 6축 조인트, 파괴될 때 가해진 힘을 알려 주는 파괴 가능한 조인트, 애니메이션 스켈레톤으로 만들어 축 늘어지게 하거나 애니메이션을 따라가게 할 수 있는 래그돌, 레이·셰이프 캐스트·오버랩 쿼리, 트리거, 캡슐 캐릭터, 결과가 단일 스레드와 비트 단위까지 같은 잡 시스템 기반 병렬 아일랜드 솔버, 강체·접촉·조인트의 디버그 드로 선([doc/physics.md](doc/physics.md)).
- **소프트 바디**: 자기 충돌, 바람, 공기 저항을 지원하는 XPBD 천, 로프, 사면체 젤리 볼륨. 핀과 어태치먼트로 강체와 양방향으로 연동됩니다([doc/physics.md](doc/physics.md)).
- **2D 물리**: 원, 캡슐, 둥근 다각형, 파괴될 수 있는 회전·직동·용접·거리·마우스 조인트, 슬립, 센서, 레이 캐스트와 셰이프 캐스트, 그리고 경사면, 계단, 발판, 밀기를 처리하는 2D 캐릭터([doc/physics.md](doc/physics.md)).
- **차량**: 스프링·댐퍼 서스펜션을 갖춘 레이 캐스트 휠, 안티롤 바, 슬립과 마찰원을 반영한 매직 포뮬러 타이어, 브레이크와 핸드브레이크, 엔진 토크 곡선, 자동 변속기.
- **애니메이션**: 스켈레톤, 클립, 블렌딩과 레이어, 상태 머신, 역운동학, 스키닝([doc/animation.md](doc/animation.md)).
- **내비게이션**: 조향 행동. 삼각형과 하이트필드로 만드는 내비게이션 메시(복셀화, 경사·단차·머리 위 여유 공간 필터링, 에이전트 반경만큼 침식, 모노톤 영역, 볼록 다각형)는 타일로 나뉘어 런타임에 장애물 주변 타일을 다시 빌드하며, 점프·사다리·문을 위한 오프메시 링크를 갖춥니다. 메시 경로 쿼리로는 영역 비용을 반영한 A*, 오프메시 링크를 통과하는 퍼널 경로, 레이캐스트, 최근접점, 벽을 따라 미끄러지는 이동이 있습니다. 군중 에이전트는 경로 회랑, 상호 속도 장애물 회피, 분리, 오프메시 점프·사다리·문을 지원합니다. 그리드 길 찾기로는 A*, 점프 포인트 탐색, 가시선, 경로 평활화, 플로 필드가 있고, 웨이포인트 그래프도 있습니다([doc/navigation.md](doc/navigation.md)).
- **AI**: 비헤이비어 트리(메모리형 및 반응형 시퀀스와 셀렉터, 병렬 노드, 데코레이터, 블랙보드), 응답 곡선을 이용한 유틸리티 선택, 상태 머신. 모두 JSON에서 불러올 수 있습니다([doc/navigation.md](doc/navigation.md)).
- **공간 속의 소리**: 게임 코드 없이 노드, 엔티티, 라이트, 파티클 이미터, 카메라를 따라가는 보이스, 음속에 따른 거리 지연과 그 지연에서 생기는 도플러, 공기 흡음, 감쇠 곡선과 콘, 헤드폰용으로 계산하는 바이노럴 렌더링, 선·면·경로 음원(강, 비, 번개 줄기), 방의 초기 반사음과 물리 레이를 이용한 차폐, 번개 줄기마다 그 방전 경로로 합성하는 천둥([doc/audio.md](doc/audio.md)).
- **합성 공간 음향**: 버스와 이펙트를 갖춘 믹서, 보이스 수 제한, 크로스페이드를 지원하는 스트리밍 음악, 3D 위치 음향, 차폐, 리버브 존. 샘플은 소리를 코드로 계산합니다. 측정한 연주를 스테레오 스펙트럼으로부터 오프라인에서 재구성할 수도 있습니다(`src/audio/spectral.hpp`)([doc/audio.md](doc/audio.md)).
- **대규모 씬**: 멀수록 거칠어지는 타일 지형, 그리고 인스턴스로 그리는 수천 개의 식물이나 돌. 먼 곳에서는 더 단순한 형태를 쓰고, Metal에서는 각 뷰와 각 섀도 맵에 보이는 그룹만 그립니다([doc/effects.md](doc/effects.md)).
- **녹화**: 어떤 프로그램이든 자신의 실행 화면을 MP4로 녹화할 수 있습니다. 창의 실제 픽셀 해상도로 HEVC 영상을 만들고 최종 믹스된 소리를 함께 담습니다([doc/control.md](doc/control.md)).
- **씬과 에셋**: 엔티티, 컴포넌트, 트랜스폼 계층 구조, 프리팹, 레벨 스트리밍, 그리고 자체 JSON 리더를 쓰는 glTF 2.0 리더([doc/scene.md](doc/scene.md), [doc/assets.md](doc/assets.md)).
- **로컬 소켓 제어**: 모든 프로그램을 `nvmen` 명령줄 도구로 조작하고, 상태를 조회하고, 스크린샷을 찍을 수 있습니다. 테스트도 이 방식으로 모든 샘플과 게임을 플레이합니다([doc/control.md](doc/control.md)).

빌려 온 것은 없습니다. Open Nvmen은 표준 C++20, 플랫폼 자체의 시스템 프레임워크, 그리고 이 프로젝트를 위해 작성한 코드만 사용합니다. 멀티미디어 디코딩은 git 서브모듈로 포함된 자매 프레임워크 nxmpeg이 맡습니다. 메시, 텍스처, 사운드 파일을 담고 있는 샘플은 없으며, 모든 형태와 그림과 소리는 프로그램이 시작될 때 계산됩니다.

## 빌드

Open Nvmen은 CMake만으로 빌드합니다. CMake 3.25와 C++20 컴파일러가 필요하고, macOS에서는 Swift 5.9 이상이 포함된 Xcode도 필요합니다. 첫 지원 플랫폼은 macOS이며, Windows와 Linux도 같은 인터페이스를 따라 지원할 예정입니다. `submodules/nxmpeg`이 있어야 하므로 `--recursive`로 클론하거나, 이미 클론한 저장소에서는 `git submodule update --init`을 실행하세요. 그런 다음 아래 명령을 실행합니다.

```
cmake --preset default
cmake --build --preset default
ctest --preset default
```

| 프리셋 | 기능 |
|---|---|
| `cmake --preset default` | `build/artifacts`에 Xcode 빌드를 구성 |
| `cmake --build --preset default` | Release 구성을 빌드 |
| `cmake --build --preset debug` | Debug 구성을 빌드 |
| `ctest --preset default` | Release 빌드의 모든 단위·화면·프로그램 테스트를 실행 |

샘플과 `nvmen` 도구는 `build/unsigned`에 생성됩니다(캐시 변수 `NVMEN_RUNNABLE_DIRECTORY`로 위치를 바꿀 수 있습니다). `add_subdirectory`를 사용해 다른 프로젝트 안에서 Open Nvmen을 빌드할 수도 있습니다.

프로그램 테스트는 실제 창을 엽니다. 각 샘플을 Metal과 OpenGL에서 실행하고, 제어 소켓을 통해 조작하고 점검합니다.

## 샘플

모든 샘플은 창에서 실시간으로 실행되는 프로그램으로, 매 프레임을 새로 시뮬레이션하고 새로 그립니다. 기본적으로 Metal로 시작하며, `--graphics opengl`을 붙이면 OpenGL로 시작합니다. 아래 그림은 프로그램 테스트가 `nvmen screenshot`으로 찍은 것으로, 왼쪽이 Metal, 오른쪽이 OpenGL이며, 두 백엔드에서 씬을 같은 순간에 일시 정지한 화면입니다. Resonance의 그림은 이 페이지 위쪽에 있습니다.

모든 샘플은 시작할 때 계산한 소리를 재생하며, 녹음된 소리는 없습니다. 배경 환경음은 루프가 아니라 끝없이 이어집니다. 무작위로 고른 테이크가 느리고 불규칙한 음량 변화 속에서 크로스페이드되고, 울음소리마다 8\~12가지 변형이 있습니다. 3D 샘플(ocean, lake, mountains, volcano, alien-star, battle-station, machine-world, star-battle)에서 왼쪽 버튼으로 드래그하면 카메라가 정해진 경로를 계속 따라가면서 바라보는 대상을 중심으로 공전합니다. 스크롤하거나 핀치하면 확대·축소되고, 오른쪽 클릭하면 시점이 초기화됩니다. `nvmen view`는 회전 상태를 알려 주고, `nvmen view reset`은 이를 초기화합니다. 소리에는 별도의 테스트가 있으며, 통과합니다.

| 샘플 | Metal | OpenGL |
|---|---|---|
| **ocean**(`samples/ocean`, Ocean.app): 르네상스 시대 함대(갤리언 두 척, 캐럭 한 척, 캐러벨 한 척, 모두 코드로 제작)가 크고 작은 여러 규모의 풍파 위를 항해합니다. 배는 너울을 따라 앞뒤와 좌우로 흔들리고, 바다에는 일었다가 사라지는 거품, 햇빛의 반짝임, 흘러가는 구름, 움직이는 해가 보입니다<br>*소리:* 파도와 바람, 배마다 함께 움직이는 뱃머리의 물살 소리와 선체의 삐걱거림, 카메라 위의 갈매기 | <img src="doc/screenshots/ocean-metal.png" width="400"> | <img src="doc/screenshots/ocean-opengl.png" width="400"> |
| **mountains**(`samples/mountains`, Mountains.app): 하루 동안 움직이는 햇빛 아래 22 km에 걸쳐 이어진 산맥의 설봉. 흘러가는 구름과 함께 움직이는 구름 그림자, 연무가 있고, 카메라가 골짜기 사이를 천천히 비행합니다<br>*소리:* 고도에 따라 섞이는 두 겹의 바람과 능선의 돌풍, 지면 가까이에서 들리는 골짜기 시냇물, 멀리서 들리는 맹금류의 울음 | <img src="doc/screenshots/mountains-metal.png" width="400"> | <img src="doc/screenshots/mountains-opengl.png" width="400"> |
| **lake**(`samples/lake`, Lake.app): 산봉우리와 구름이 비치는 산속 호수. 잔물결과 돌풍이 일고, 소나기가 수면에 동심원을 그리며, 계류줄에 묶인 노 젓는 배가 떠다닙니다<br>*소리:* 똑같이 반복되는 법이 없는 찰랑이는 물소리, 새소리, 산들바람. 소나기가 지나가면 계산으로 만든 빗소리가 커지고 새들은 잠잠해지며, 배가 물에 철썩이고 부딪는 소리는 떠다니는 배를 따라갑니다 | <img src="doc/screenshots/lake-metal.png" width="400"> | <img src="doc/screenshots/lake-opengl.png" width="400"> |
| **volcano**(`samples/volcano`, Volcano.app): 해 질 녘의 화산섬. 용암이 다섯 갈래로 바다까지 흘러내려 물과 만나는 곳에서 김을 뿜습니다. 불꽃 3,500개가 솟구치는 분수와 화산탄, 떠다니는 불티 5,000개가 빛을 받은 화산재 기둥 속으로 솟아오르고, 기둥 안에서는 번개가 번쩍이며, 분화구와 용암류 위로 아지랑이가 일렁입니다. 이 모두를 천천히 공전하는 카메라로 보여 줍니다<br>*소리:* 깊은 울림과 바람, 분화구에서 부글거리고 용암류를 따라 타닥거리는 용암, 번개 줄기마다 그 위치에서 343 m/s의 음속으로 거리만큼 늦게 도착하는 천둥, 분화구의 폭발음 | <img src="doc/screenshots/volcano-metal.png" width="400"> | <img src="doc/screenshots/volcano-opengl.png" width="400"> |
| **storm**(`samples/storm`, Storm.app): 비 내리는 평원을 가로지르는 뇌우를 연못가에서 듣습니다. 번개가 칠 때마다 폭풍 구름이 안쪽에서 빛나고, 그 번개 줄기의 방전 경로로 만든 천둥이 줄기의 가장 가까운 지점에서 소리가 오는 데 걸리는 시간만큼 지난 뒤 도착해, 줄기를 따라 우르릉거리며 이어집니다. 이 샘플의 테스트는 천둥의 지연, 방향, 움직임을 번개 줄기마다 대조하며, 통과합니다 | *스크린샷 추가 예정* | *스크린샷 추가 예정* |
| **particles**(`samples/particles`, Particles.app, 개발 중: 실행되지만 일부 점검이 아직 실패함): 상태가 지속되는 GPU 파티클 시스템. 그라인더 불꽃이 강철 벽에 튕기며 부딪힐 때 더 작은 불꽃을 흩뿌리고, 조명과 셀프 섀도잉이 적용된 연기와 불티가 불 피운 드럼통에서 피어오릅니다. 댐이 무너지며 쏟아진 물은 수조 안에서 잔잔해지고 빛을 굴절시키는 액체 표면으로 그려지며, 입자 200,000개로 이루어진 먼지 폭풍이 바람을 타고 소용돌이치며 지나갑니다 | *스크린샷 추가 예정* | *스크린샷 추가 예정* |
| **alien-star**(`samples/alien-star`, AlienStar.app): 표면이 맥동하고 코로나와 일곱 개의 플라스마 홍염이 있는 주황색 항성, 줄무늬와 고리가 있고 암석 위성을 거느린 거대 가스 행성, 열두 부분으로 이루어진 소행성대, 그리고 블룸과 렌즈 플레어가 들어간 성운과 별밭<br>*소리:* 깊은 드론, 항성에 가까워질수록 커지는 플라스마의 포효, 움직이며 웅웅거리는 고리 행성, 조용한 우주 음악 | <img src="doc/screenshots/alien-star-metal.png" width="400"> | <img src="doc/screenshots/alien-star-opengl.png" width="400"> |
| **battle-station**(`samples/battle-station`, BattleStation.app): 기계 장치로 뒤덮인 달만 한 크기의 우주 정거장. 적도의 트렌치, 자오선을 따라 뻗은 리브, 수천 개의 표면 블록이 있고, 극지의 크라운에서는 충전되는 동안 렌즈와 코어와 플라스마 빔이 맥동합니다. 대기가 있는 행성을 배경으로 순찰선들이 정거장 주위를 돕니다. 카메라는 트렌치로 뛰어들어 리브를 따라 달리다가 극 위로 올라갑니다<br>*소리:* 우주의 낮은 웅웅거림, 빔의 30초 충전에 맞춰 높아지는 반응로의 고음, 순찰선 열 척의 엔진음, 조용한 우주 음악 | <img src="doc/screenshots/battle-station-metal.png" width="400"> | <img src="doc/screenshots/battle-station-opengl.png" width="400"> |
| **machine-world**(`samples/machine-world`, MachineWorld.app): 대기 아래 기계 장치로 지어진 행성이 2분짜리 하루를 주기로 자전합니다. 탑의 도시, 빛나는 이음매, 돌아가는 톱니바퀴, 미끄러지는 판과 피스톤, 파이프와 비컨이 있고, 위성 하나가 공전합니다. 비행은 궤도에서 시작해 탑 사이로 내려갔다가 다시 솟아오르며, 고도에 따라 디테일이 나타납니다<br>*소리:* 고도가 높아질수록 고공의 바람 소리가 커지면서 잦아드는 공장의 웅웅거림, 제자리에서 맞물려 돌아가는 거대한 바퀴, 조용한 우주 음악 | <img src="doc/screenshots/machine-world-metal.png" width="400"> | <img src="doc/screenshots/machine-world-opengl.png" width="400"> |
| **star-battle**(`samples/star-battle`, StarBattle.app): 각각 전투기 16대와 실드를 두른 주력함으로 이루어진 두 함대가 행성 상공에서 싸웁니다. 전투기는 편대로 비행하다가 조향 행동으로 추격하고 회피하고 지그재그로 기동하며, 목표의 진행 방향을 앞질러 조준합니다. 광탄의 명중은 레이 테스트로 판정하고, 실드는 맞은 자리에서 물결치며, 전투기는 폭발해 파편이 된 뒤 다시 출격합니다. 카메라는 추격, 어깨 너머, 공전, 주력함 숏을 번갈아 보여 줍니다<br>*소리:* 발사된 위치에서 들리는 전투기의 발사음과 포탑의 포성, 폭발 위치에서 나는 폭발음, 속도에 따라 음높이가 변하는 가장 가까운 전투기 네 대의 엔진음, 주력함의 웅웅거림, 액션 음악 | <img src="doc/screenshots/star-battle-metal.png" width="400"> | <img src="doc/screenshots/star-battle-opengl.png" width="400"> |
| **collision**(`samples/collision`, Collision.app, 개발 중: 실행되지만 일부 점검이 아직 실패함): 두 나선 은하가 스쳐 지나가며 조석 꼬리와 다리를 뻗어 내고 하나로 합쳐집니다. 150만 개의 별을 서로의 헤일로, 벌지, 원반 속에서 움직이는 테스트 입자로 GPU에서 시뮬레이션합니다. 늙은 노란 별과 젊은 푸른 별, 분홍빛 별 생성 덩어리, 먼지 띠, 블룸이 들어간 HDR 벌지가 먼 은하들이 흩어진 별밭 앞에 놓입니다. 마우스로 은하를 드래그하면 은하가 움직이고 별들은 동역학에 따라 뒤따릅니다. 빈 공간을 드래그하면 카메라가 공전하고, 스크롤하면 확대·축소되며, R을 누르면 처음부터 다시 시작합니다. `merger`와 `audio` 명령에 응답합니다<br>*소리:* 은하 아래에 깔리는 깊은 드론과 울림, 여기에 병합의 조석 응력에 따라 음량과 음높이가 올라가는 두 번째 음의 물결이 더해져, 은하들이 서로를 찢을수록 소리가 고조되고 병합된 잔해가 안정되면 가라앉습니다 | <img src="doc/screenshots/collision-metal.png" width="400"> | <img src="doc/screenshots/collision-opengl.png" width="400"> |
| **palace**(`samples/palace`, Palace.app): 라이트 트레이싱으로 그린 로마식 아트리움. 세로 홈이 난 코린트식 기둥, 지붕의 트인 구멍 아래에서 물결이 이는 임플루비움, 프레스코 벽, 대리석 바닥, 일렁이는 청동 화로, 아치 너머의 사이프러스가 있습니다. 카메라가 걷는 동안 해가 하늘을 가로지릅니다. `light mode`로 래스터, 하이브리드, 패스 트레이싱을 전환하며, 그림은 하이브리드입니다<br>*소리:* 임플루비움의 물소리, 정원의 새, 타닥거리는 화로, 산들바람, 차분한 테마 음악 | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="400"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="400"> |
| **pharaoh**(`samples/pharaoh`, Pharaoh.app): 라이트 트레이싱으로 그린 이집트 신전. 바깥에는 늦은 오후의 빛 속에 부조 프리즈를 두른 탑문, 거상, 오벨리스크, 흔들리는 야자수, 걸어 다니는 사람들이 있습니다. 이어서 카메라는 파피루스 기둥, 별이 그려진 천장, 연꽃 연못, 금박 왕좌가 있는 다주식 홀로 올라가며, 홀은 등불과 지붕 틈으로 드는 햇살이 밝힙니다. 그림은 래스터 모드로 그린 신전 바깥입니다<br>*소리:* 사막의 바람, 기름 등잔, 연꽃 연못, 프리지안 도미넌트 선법의 테마 음악 | <img src="doc/screenshots/pharaoh-metal.png" width="400"> | <img src="doc/screenshots/pharaoh-opengl.png" width="400"> |
| **resonance**(`samples/resonance`, Resonance.app): 헤드폰에 맞춰 만든 11분짜리 공간 음향 모음곡. 청취자는 사방이 하늘로 트인, 물에 잠긴 원형 신전의 폐허에 서 있습니다. 주위에는 거대한 북 여덟 개, 매달린 불꽃 등불, 불의 고리, 회랑의 합창단이 있습니다. 그리고 열네 번 신전을 떠납니다. 오로라 아래로, 해 질 녘 바다 위로, 초록빛 아침을 가로질러, 새벽빛에 따뜻하게 물든 능선을 따라, 사막 위로, 봉화의 골짜기를 따라 아래로, 한낮의 바다와 달밤의 바다 위로, 가을 저녁 속으로, 첫 햇살을 받은 적갈색 봉우리들을 지나, 폭풍 치는 바다를 뚫고, 새벽 속으로, 아침 바다 위로, 마지막으로 해돋이의 빛에 물든 잔잔한 물을 건너갑니다. 폭풍 속에서는 신전의 부서진 돔 뒤로 은하가 하늘에서 떨어집니다. 오프닝의 글귀와 악장 제목은 불티에서 모여들었다가 다시 흩날려 사라집니다. 여덟 악장(Fire(불), Drums(북), Beacons(봉화), Oath(맹세), Bells(종), Storm(폭풍), Dawn(새벽), Grace(은총))은 저마다 절정으로 치달은 뒤, 다음 악장이 시작되기 전에 끝을 맺습니다. 비는 두 장면에서만 내리고, 마지막 장면은 고요합니다. 폭풍은 지나갔고, 새벽이 빛나며, 합창단의 노래가 작품을 끝까지 이끕니다. 드래그해서 고개를 돌리면 소리도 함께 돌아갑니다. 오프닝에서는 엔진 이름을 로마 대문자로 보여 주고, 헤드폰을 쓰라고 안내한 뒤 카운트다운합니다. 처음부터 재생할 때마다 창의 실제 픽셀 해상도로 소리와 함께 다운로드 폴더에 MP4로 녹화되며, `--record off`로 끌 수 있습니다<br>*소리:* 북, 종, 합창, 호른, 현악기, 불, 물, 바람, 천둥까지 모두 합성음이며, 지연, 도플러, 머리 전달 필터링, 홀 잔향으로 공간에 배치 | <img src="doc/screenshots/resonance-temple.jpg" width="400"> | *아직 확인하지 않음* |
| **starfarer**(`samples/starfarer`, Starfarer.app): 우주선이 73곳을 지나는 한 시간 남짓한 여행. 지구에서 안드로메다은하까지 갔다가 돌아오는 길을 움직이는 카메라로 찍습니다. 자세한 설명은 위에 있습니다. `voyage`와 `rays` 명령에 응답합니다<br>*소리:* 실시간으로 합성하는 60개 트랙의 오케스트라, 그리고 속도, 거리, 방향에서 계산한 엔진, 바위, 천둥 | <img src="doc/screenshots/starfarer-andromeda.jpg" width="400"> | <img src="doc/screenshots/starfarer-opengl.jpg" width="400"> |
| **jurassic**(`samples/jurassic`, Jurassic.app, 신규: 움직이는 모습은 아직 확인하지 않음): 해 뜰 무렵 강가 평원의 공룡 네 종 열여섯 마리를 열다섯 장면으로 찍은 영화. 위에서 설명함. `valley` 명령에 응답한다<br>*소리:* 실시간으로 합성하는 60트랙 음악, 계산으로 만든 동물 울음소리, 몸무게에 따른 발소리, 여치류와 강물 소리 | <img src="doc/screenshots/jurassic-herd.jpg" width="400"> | *스크린샷 추가 예정* |
| **soundscape**(`samples/soundscape`, Soundscape.app): 공간 음향. 합성한 드론이 도플러 효과와 함께 청취자 주위를 돌고, 벽 뒤를 지날 때는 차폐됩니다. 리버브 존 안에서 계산으로 만든 배경 바람 소리와 음악 버스의 계산된 테마 음악 위로 4초마다 차임이 울리고, 미터가 각 버스의 레벨을 보여 줍니다. `audio`와 `scene` 명령에 응답하며, 테스트는 모든 버스의 미터를 점검합니다 | <img src="doc/screenshots/soundscape-metal.png" width="400"> | <img src="doc/screenshots/soundscape-opengl.png" width="400"> |
| **hello**(`samples/hello`, Hello.app): 가장 작은 프로그램으로, 삼각형 두 개로 이루어진 2D 그림입니다<br>*소리:* 차분한 테마 음악과 차임 | <img src="doc/screenshots/hello-metal.png" width="400"> | <img src="doc/screenshots/hello-opengl.png" width="400"> |

### 라이트 트레이싱

palace와 pharaoh 샘플은 같은 씬을 세 가지 방식으로 그리며, `nvmen light mode`로 선택합니다. 래스터(첫 번째 교차점만, 그림자 없음), 하이브리드(트레이싱한 그림자와 반사, 1회 바운스, 디노이징 적용), 패스(완전한 패스 트레이싱, 여러 프레임에 걸쳐 수렴)입니다.

| | 래스터 | 하이브리드 | 패스 |
|---|---|---|---|
| palace, Metal | <img src="doc/screenshots/light-palace-raster-metal.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-palace-path-metal.png" width="260"> |
| palace, OpenGL | <img src="doc/screenshots/light-palace-raster-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-hybrid-opengl.png" width="260"> | <img src="doc/screenshots/light-palace-path-opengl.png" width="260"> |
| pharaoh 홀, Metal | <img src="doc/screenshots/light-pharaoh-hall-raster-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-hall-path-metal.png" width="260"> |
| pharaoh 바깥, Metal | <img src="doc/screenshots/pharaoh-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-hybrid-metal.png" width="260"> | <img src="doc/screenshots/light-pharaoh-outside-path-metal.png" width="260"> |

모든 창은 왼쪽 위 모서리에 프레임 레이트를 표시합니다. `nvmen overlay off`로 숨길 수 있으며, 스크린샷에는 나타나지 않습니다.

아래는 60 Hz 디스플레이에서 측정한 실시간 프레임 레이트로, 다른 작업도 함께 돌아가는 Apple M4 Mac에서 `nvmen status`(`fps`와 `gpu_ms`)로 읽은 값입니다. Resonance는 2026년 12월 24일에 1250x703포인트(2500x1406픽셀)로, Starfarer는 2026년 12월 29일에 960x540포인트(1920x1080픽셀)로(다른 프로그램 두 개가 같은 그래픽 칩을 쓰는 동안), 나머지는 2026년 12월 23일에 1280x720포인트로 측정했습니다.

| 샘플 | Metal | OpenGL |
|---|---|---|
| ocean | 60 fps, GPU 7.5\~11.5 ms | 58\~60 fps, GPU 11\~13 ms |
| mountains | 60 fps, GPU 7\~10 ms | 59\~60 fps, GPU 10\~11.5 ms |
| lake | 60 fps, GPU 3.5\~13 ms | 60 fps, GPU 10.5\~12.5 ms |
| hello | 60 fps, GPU 0.3 ms | 60 fps, GPU 0.2 ms |
| resonance, 바다 위 | 60 fps, GPU 14\~15 ms | 측정하지 않음 |
| resonance, 육지 위 | 26\~47 fps, GPU 14\~36 ms | 측정하지 않음 |
| resonance, 신전 안 | 24\~32 fps, GPU 26\~49 ms | 측정하지 않음 |
| starfarer | 26\~60 fps, GPU 14\~40 ms | 측정하지 않음 |

## 게임

데모 게임은 플레이, 물리, 이펙트, 합성 사운드가 한데 어우러진 완전한 게임에서 엔진이 무엇을 할 수 있는지 보여 줍니다. 샘플과 마찬가지로, 보여 주고 들려주는 모든 것을 계산으로 만듭니다.

| 게임 | 조작 | Metal | OpenGL |
|---|---|---|---|
| <img src="games/saltmere/icon.svg" width="48" align="left"> **Saltmere**(`games/saltmere`, Saltmere.app, 개발 중: 최신 버전은 아직 실행해 보지 않음): 3인칭 섬 게임. 발 역운동학과 물리 캐릭터 컨트롤러를 갖추고 스키닝을 적용한 등산객이 700 m 크기의 절차적 섬을 돌아다니며, 해가 지기 전에 어망용 유리 부표 열 개를 모으고 정상의 봉화를 밝힙니다. 섬에는 해안에 거품이 이는 풍파의 바다, 오후에서 해 질 녘으로 움직이는 해와 어두워진 뒤의 별, 그리고 불·연기·불티 파티클이 있습니다. 해안은 텍스처를 입힌 모래와 잔디, 지의류로 덮인 갈라진 바위로 이루어져 있고 풀포기와 해변 자갈이 있으며, 등산객은 주름이 잡힌 립스톱 천 옷을 입고 있습니다. 소리는 모두 계산으로 만듭니다. 가장 가까운 해안의 파도, 고도에 따라 세지는 바람, 낮의 새와 해 질 녘의 귀뚜라미, 모래·풀·바위·물을 밟는 발소리, 유리 부딪는 소리, 적응형 음악이 있습니다. `game`, `game start`, `game demo on` 또는 `off` 명령에 응답합니다 | 이동 W/A/S/D, 달리기 Shift, 점프 Space, 시작 Return, 카메라 회전과 기울이기 화살표 키, 일시 정지 P. 드래그로 카메라 공전, 스크롤이나 핀치로 확대·축소 | <img src="doc/screenshots/saltmere-metal.png" width="300"> | <img src="doc/screenshots/saltmere-opengl.png" width="300"> |
| <img src="games/dustline/icon.svg" width="48" align="left"> **Dustline**(`games/dustline`, Dustline.app, 개발 중: 실행되지만 일부 점검이 아직 실패함): 자갈길 랠리 스테이지. 레이 캐스트 차량(서스펜션, 타이어 슬립, 6단 변속기)으로 구현한 사륜구동 해치백을 몰고 제한 시간 6분 안에 오래된 석회암 채석장을 두 바퀴 돕니다. 짚단, 기름통, 팰릿, 나무 울타리는 파괴 가능한 조인트로 이어진 강체이며, 쓰러뜨리면 점수를 얻습니다. 먼지, 튀는 자갈, 불꽃, 나뭇조각은 GPU 파티클입니다. 엔진, 변속기의 고음, 자갈, 충돌 소리는 합성음입니다 | 가속 W, 브레이크와 후진 S, 조향 A/D, 핸드브레이크 Space, 차량 복구 R, 카메라 전환 C, 시작 Return, 일시 정지 P. 드래그로 카메라 공전, 스크롤로 확대·축소 | *스크린샷 추가 예정* | *스크린샷 추가 예정* |
| <img src="games/farlight/icon.svg" width="48" align="left"> **Farlight**(`games/farlight`, Farlight.app, 개발 중: 실행되지만 일부 점검이 아직 실패함): 우주 전투. 바다 행성 상공에서 회전하는 고리형 정거장을 다섯 차례 밀려오는 습격자 스키프와 미사일을 쏘는 랜서로부터 지킵니다. 습격자는 내비게이션의 조향 행동으로 비행하고, 격추된 기체는 강체로 부서져 무중력 상태에서 고리에 튕기며, 폭발은 저마다 포인트 라이트를 하나씩 갖는 GPU 불·연기·불꽃입니다. 소리는 모두 합성해 공간에 배치합니다. 그림자는 레이 트레이싱이 아니라 래스터 방식입니다 | 피치와 요 화살표 키, 롤 A/D, 스로틀 조절 W/S, 기관포 Space, 미사일 X, 다음 목표 선택 Z, 시점 전환 C, 시작 Return, 일시 정지 P. 드래그로 카메라 공전, 스크롤로 확대·축소 | *스크린샷 추가 예정* | *스크린샷 추가 예정* |
| <img src="games/tidewick/icon.svg" width="48" align="left"> **Tidewick**(`games/tidewick`, Tidewick.app, 개발 중: 실행되지만 일부 점검이 아직 실패함): 가로등지기가 폭풍우 치는 밤에 비에 젖은 항구 마을을 가로지릅니다. 여정은 The Quay(부두), The Slate Roofs(슬레이트 지붕), The Cannery(통조림 공장), The Cliff Stair(절벽 계단), The Lighthouse(등대)의 다섯 밤으로 이어집니다. 주인공은 활공 코트, 갈고리 줄, 숨은 것을 드러내는 랜턴을 지니고 있습니다. 가스등은 체크포인트이고, 기름병은 점수가 되며(100개마다 목숨 하나 추가), 바닷게, 뛰어오르는 하수구 뱀장어, 철제 잠수종 보행자, 등불나방이 길을 막습니다. 마지막에는 보스 Dredgemaw가 기다리며, 박혀서 움직이지 못하는 집게발을 네 번 밟아야 합니다. 그림, 음악, 소리는 모두 코드로 계산하며, 파일은 아이콘 하나뿐입니다. 테스트는 `nvmen.game.tidewick.metal`과 `.opengl`입니다 | 이동 화살표 키 또는 A/D, 점프 Space 또는 Z(공중에서 누르고 있으면 활공), 달리기 Shift, 갈고리 던지기 X 또는 C, 줄 감기 위쪽 화살표 또는 W, 줄 풀기 아래쪽 화살표 또는 S, 줄 놓기 점프, 일시 정지 P 또는 Esc, 확인 Return, 게임패드 스틱으로도 이동 가능. 플레이 중에는 왼쪽 클릭으로 포인터 쪽으로 갈고리를 던지거나 줄을 놓고, 메뉴에서는 포인터를 올려 선택하고 클릭해 결정 | *스크린샷 추가 예정* | *스크린샷 추가 예정* |
| <img src="games/platformer/icon.svg" width="48" align="left"> **Sorrel**(`games/platformer`, Platformer.app, 개발 중: 실행되지만 일부 점검이 아직 실패함): 붉은여우가 네 개의 레벨을 거쳐 집으로 돌아가는 여정. 해 질 녘 숲, 수정 동굴, 산속 시냇물을 지나 마지막에 멧돼지가 기다리는 횃불 밝힌 폐허에 이르며, 여정 지도, 체크포인트, 엔딩, 크레디트가 있습니다. 그림과 소리는 모두 코드로 만듭니다 | 이동 좌우 화살표 또는 A/D, 달리기 Shift 또는 X, 점프 Space, 위쪽 화살표, W 또는 Z, 일시 정지 Esc 또는 P, 다시 시작 R. 타이틀, 지도, 일시 정지, 크레디트 화면의 버튼은 마우스로 클릭 | *스크린샷 추가 예정* | *스크린샷 추가 예정* |

`games/`에 새 게임이 추가될 때마다 조작법과 스크린샷을 여기에 싣습니다.

## 명령줄에서 프로그램 제어하기

Open Nvmen으로 빌드한 모든 프로그램은 세션 이름이 붙은 로컬 Unix 소켓에서 요청을 기다리고, `nvmen` 도구가 그 소켓과 통신합니다. 요청은 텍스트 한 줄, 응답은 JSON 한 줄입니다. 모든 프로그램은 `status`, `screenshot`, `pixel`, `resize`, `key`, `quit`에 응답합니다. 씬은 여기에 더해 `pause`, `resume`, `time`, `step`, `camera`, `sun`, `features`에, 캔버스는 `pause`, `resume`, `time`, `step`에, 라이트 트레이싱 샘플은 `light`에 응답합니다.

```
build/unsigned/Ocean.app/Contents/MacOS/Ocean --session demo --graphics opengl &
build/unsigned/nvmen --session demo status
build/unsigned/nvmen --session demo pause
build/unsigned/nvmen --session demo screenshot ocean.png
build/unsigned/nvmen --session demo quit
```

프로그램은 `--session NAME`, `--graphics metal|opengl`, `--size WIDTHxHEIGHT`, `--resolution points|retina`, `--render-scale full|adaptive` 옵션을 받습니다. 명령, 옵션, 응답은 [doc/control.md](doc/control.md)에서 설명합니다.

## 디렉터리 구조

```
CMakeLists.txt      빌드 정의(단독 빌드 또는 add_subdirectory)
CMakePresets.json   구성, 빌드, 테스트 프리셋
src/                엔진, 모듈마다 폴더 하나
samples/            엔진을 보여 주고 테스트하는 작은 프로그램
games/              데모 게임, 저마다 고유한 아이콘 포함
tests/              단위, 화면, 프로그램 테스트
doc/                설계 문서, 가이드, 스크린샷
logos/              엔진 로고(단독). 로마 대문자로 새긴 이름은 별도 파일
scripts/macos/      빌드한 앱을 서명하고 패키징하는 deploy.sh(cmake 타깃 nvmen_sign과 nvmen_deploy)
submodules/nxmpeg   오디오 디코딩에 쓰는 멀티미디어 프레임워크
```

## 문서(영어)

| 문서 | 내용 |
|---|---|
| [architecture.md](doc/architecture.md) | 설계: 모듈, 의존성, 규칙, 테스트, 빌드 순서 |
| [core.md](doc/core.md) | 메모리, 잡, 컨테이너, 이름, 수치, 로깅, 리플렉션, 직렬화, 파일, 시간 |
| [scene.md](doc/scene.md) | 엔티티, 컴포넌트, 트랜스폼, 카메라, 라이트, 프리팹, 스트리밍, 씬 포맷 |
| [render.md](doc/render.md) | 실시간 셰이딩, 텍스처, 라이트, 라이트 그리드, 그림자 |
| [text.md](doc/text.md) | 벡터 글꼴: 윤곽선 읽기, 모든 크기의 글자, 텍스트 줄 |
| [assets.md](doc/assets.md) | glTF 2.0 리더와 메시 전처리 |
| [animation.md](doc/animation.md) | 클립, 포즈, 블렌딩, 상태 머신, 역운동학, 스키닝 |
| [physics.md](doc/physics.md) | 강체, 충돌, 조인트, 쿼리, 트리거, 캐릭터, 래그돌, 차량 |
| [navigation.md](doc/navigation.md) | 조향, 내비게이션 메시, 경로 쿼리, 군중, 그리드 탐색, 의사 결정 |
| [light.md](doc/light.md) | 레이 트레이싱, 패스 트레이싱, 디노이저, palace와 pharaoh 샘플 |
| [effects.md](doc/effects.md) | 레시피로 계산하는 자연 현상, 글자, 나무, 파티클 시스템 |
| [audio.md](doc/audio.md) | 믹서, 사운드, 음악, 공간 음향과 바이노럴 사운드, 리버브, Resonance의 악보 |
| [control.md](doc/control.md) | 세션, 제어 소켓, 모든 명령, 녹화, `nvmen` 도구 |

## 라이선스

MIT. [LICENSE](LICENSE)를 참고하세요.
