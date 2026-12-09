# Techlab4_Week10_Team3 — 스켈레탈 메시와 스키닝

> 크래프톤 정글 게임테크랩 4기 · 10주차 (2026-10-30 ~ 2026-11-05) · 3팀
> 9주차 엔진의 커밋 이력을 이어받았습니다.

## 개요

스켈레탈 메시를 불러와 CPU와 GPU 두 방식으로 스키닝하고, 스켈레탈 메시 에디터에서 본을 보고 고를 수 있게 했습니다.
팀은 OBB 트리로 데칼 투영을 가속했고, 직렬화는 JSON에서 `FArchive`로 옮겼습니다.

## 팀

`SeokwonPark`(박석원), `HYOJEONGYANG`, `Kim Gyeongjae`, `CHOI KANG IN`

## 주요 기능

- `USkeletalMeshComponent`, CPU 스키닝과 GPU 스키닝
- 스켈레탈 메시 에디터: 본 시각화, 화면 공간 본 피킹, 기즈모
- 데칼: OBB 트리 가속, 직교·원근 투영 전환, Additive 블렌드
- HHT `STRUCT()` 파서, `UStruct`, 클래스 기본 객체(CDO)
- JSON 직렬화를 `FArchive`로 교체, 에셋 지연 로딩
- GPU 타이머

## 내가 맡은 부분

- **스키닝**: CPU 스키닝, `SkeletalMeshComponent`, 에디터 스키닝 테스트, GPU 스키닝
- **직렬화**: 스키닝 데이터 직렬화, JSON 코드를 `FArchive` 방식으로 교체
- **리플렉션**: `STRUCT()` 파서, `UStruct`, CDO
- **에셋**: `AssetManager`를 지연 로딩으로 변경
- **렌더링·시연**: 스켈레탈 메시 외곽선, 시연용 데모 씬

## 구조

```mermaid
flowchart LR
    FBX[FBX] --> SK["USkeletalMesh<br/>Bones · Weights"]
    SK --> Comp[USkeletalMeshComponent]
    Comp -->|본 행렬| Mode{스키닝 방식}
    Mode -->|CPU| CPU["CPU에서 정점 변환<br/>동적 VB 갱신"]
    Mode -->|GPU| GPU["Vertex Shader에서 변환<br/>본 행렬 상수 버퍼"]
    CPU --> Draw[Draw]
    GPU --> Draw
```

## 빌드 및 실행

1. 서브모듈을 받습니다: `git submodule update --init --recursive`
2. `SlnGenerator.bat`으로 `Hitori.slnx`를 생성합니다.
3. Visual Studio 2022에서 `x64`로 빌드하고 에디터를 실행합니다.

## 저장소 이력

이전: [Week09](https://github.com/Seokwon-Park/Techlab4_Week09_Team2) · 다음: [Week11](https://github.com/Seokwon-Park/Techlab4_Week11_Team1)
