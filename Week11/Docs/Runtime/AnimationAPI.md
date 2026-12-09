# 애니메이션 공통 API 명세 제안 v1

작성 기준: 2026-11-06의 Hitori 소스, 로컬 UnrealEngine 소스, LMS Week11 예제.

이 문서는 A/B/C/D의 구현 경계를 정하는 제안입니다. 선언은 [AnimationAPI.proposed.h](AnimationAPI.proposed.h)에 모았습니다. 실제 엔진에 적용한 코드가 아니며, 구현 시 아래 파일 단위로 나누고 HHT 선언을 붙입니다. 헤더의 내부 저장 멤버와 함수 구현은 의도적으로 생략했습니다.

## 1. 이번에 고정할 구조

```text
URenderAsset                     UObject
├─ USkeleton                     ├─ UAnimDataModel
└─ UAnimationAsset               └─ UAnimInstance
   ├─ UAnimSequenceBase             ├─ UAnimSingleNodeInstance
   │  └─ UAnimSequence              └─ UCharacterAnimInstance
   └─ UBlendSpace
      └─ UBlendSpace1D

FAnimNode_Base
├─ FAnimNode_AssetPlayerBase
│  ├─ FAnimNode_SequencePlayer
│  └─ FAnimNode_BlendSpacePlayer
├─ FAnimNode_TwoWayBlend
└─ FAnimNode_StateMachine
```

언리얼/LMS의 자산·인스턴스·노드 분리는 유지합니다. 그래프는 C++ 객체와 FPoseLink로 구성하고, Blueprint 컴파일러·AnimInstanceProxy·병렬 평가·CompactPose·LOD별 본 재매핑은 도입하지 않습니다. 모든 애니메이션 API는 우선 게임 스레드에서만 호출합니다.

| 실제 확인한 엔진 구조 | 이번 설계 결정 |
|---|---|
| `FTransform::Rotation`은 `FRotator` | 애니메이션 전용 `FAnimBoneTransform`에서 `FQuat` 유지 |
| `FBoneInfo`에 이름·부모·로컬 바인드·역바인드가 있음 | 메시의 기존 본 배열과 역바인드 유지, 공유 Skeleton에 이름·부모·Quaternion 바인드 저장 |
| `UAssetManager` 및 JSON 객체 참조가 `URenderAsset` 기준 | Skeleton/AnimationAsset도 당분간 URenderAsset 상속 |
| `FName`, `FVector`, `FQuat`, `FMath::Slerp`가 존재 | 기존 타입 재사용, LMS의 FVector3f/FQuat4f 이름은 도입하지 않음 |
| `FFrameRate`는 확인한 Runtime에 없음 | 분자/분모만 가진 작은 타입 추가 |
| SkinnedMeshComponent에 CPU/GPU 경로와 전환 API가 있음 | 새 스키닝 경로를 만들지 않고 같은 ComponentSpaceTransforms 전달 |
| `APawn`은 있으나 ACharacter 구현은 확인되지 않음 | Character와 이동 상태는 C가 추가, AnimInstance는 기본 Pawn에 없는 GetVelocity를 직접 가정하지 않음 |

URenderAsset 상속은 이름상 완벽하지 않지만 현재 클래스는 경로 저장 기능만 가지고 있습니다. 이번 작업에서 전체 자산 계층을 개편하지 않고 기존 AssetManager·Reflection 연결을 사용하기 위한 선택입니다. 언리얼의 UAnimationAsset은 UObject에서 직접 상속하므로 이 부분은 의도적인 차이입니다.

## 2. 파일과 담당

아래는 구현 시의 제안 경로입니다. 현재 작성한 것은 Docs 아래 두 파일뿐입니다.

| 제안 경로 | 주도 | 주요 타입 |
|---|---|---|
| `Runtime/Animation/AnimationTypes.h` | A/B 합의, A 작성 | FAnimBoneTransform, FLocalPose, FFrameRate |
| `Runtime/Animation/Skeleton.h` | A | USkeleton, FReferenceSkeleton, FMeshBoneInfo |
| `Runtime/Animation/AnimationAsset.h` | A | UAnimationAsset |
| `Runtime/Animation/AnimDataModel.h` | A | UAnimDataModel, FRawAnimSequenceTrack, FBoneAnimationTrack |
| `Runtime/Animation/AnimSequenceBase.h`, `AnimSequence.h` | A | 시퀀스 자산·샘플링 |
| `Runtime/Animation/AnimationAssetIO.h` | A | 저장·로드 |
| `Runtime/Animation/AnimNodeBase.h`, `AnimationRuntime.h` | B | Context, PoseLink, 포즈 블렌딩 |
| `Runtime/Animation/AnimInstance.h`, `AnimSingleNodeInstance.h` | B | 인스턴스·재생 제어 |
| `Runtime/Animation/BlendSpace.h`, `BlendSpace1D.h` | B | BlendSpace 스키마 |
| `Runtime/Animation/AnimNodes/AnimNode_*.h` | B, StateMachine은 C | 재생·블렌드·상태 노드 |
| `Runtime/Animation/AnimPlaybackTypes.h` | B/D 합의, B 작성 | 구간·UpdateId(Update 횟수)·PlaybackId·Update Rate |
| `Runtime/Animation/AnimNotifies/AnimNotifyTypes.h`, `AnimNotifyQueue.h` | D | 저장 이벤트·실행 문맥·큐 |
| `Runtime/GameFramework/CharacterAnimInstance.h` | C | 캐릭터 입력·상태 정책 |
| `Editor/AnimationSequenceEditor/AnimationSequenceEditor.h` | D | FAnimationSequenceEditor : FAssetEditor |

기존 `SkeletalMeshComponent`는 B, `SkeletalMesh`의 Skeleton 참조 추가와 AssetManager·FBX 임포터는 A, EditorManager/Content Drawer는 D가 수정합니다. AActor의 Notify 수신 가상 함수는 C가 추가합니다. 이름이나 시그니처 변경은 관련 담당자와 함께 반영합니다.

## 3. Skeleton과 포즈

- 엔진 기준은 기존 임포터 그대로 **Z-up·왼손 좌표계·cm**, 시간은 초입니다. 메시와 애니메이션은 같은 축·단위 기준을 사용합니다. 메시 임포트는 장면을 먼저 변환하고, 애니메이션 임포트는 원본 레이어를 평가한 뒤 결과 변환에 축·단위를 적용합니다.
- USkeleton은 본 이름·부모 인덱스·바인드 로컬 포즈의 기준입니다. USkeletalMesh에는 기존 `TArray<FBoneInfo>`를 유지해 GPU/CPU 코드와 역바인드를 보존합니다.
- 메시와 Skeleton은 본 개수·순서·이름·부모·바인드 포즈가 호환되어야 합니다. 불일치 시 로드/연결을 실패시킵니다. A는 메시 베이크 버전과 Skeleton 참조를 함께 갱신하고 기존 베이크는 재임포트 대상으로 안내합니다.
- 클립은 임포트 때 이름으로 매핑한 뒤 Skeleton 인덱스로 저장합니다. 트랙 누락은 허용하지만 존재하는 트랙의 부모 관계 불일치, 중복 이름/인덱스, 알 수 없는 본은 거부합니다. 메시 기준 Skeleton을 사용하므로 클립에는 모든 본의 키가 있을 필요가 없습니다.
- 본 이름 비교는 기존 메시와 같은 대소문자 구분 FString입니다. Notify/상태 이름은 FName입니다. FName의 프로세스 내부 인덱스는 저장하지 않고 문자열로 저장합니다.
- 최초 버전은 루트 하나, 부모 선행 인덱스, 전체 본 배열의 1:1 포즈를 사용합니다. 다중 루트 자산은 임의 합성하지 않고 오류를 반환합니다.
- FLocalPose는 Skeleton 참조와 동일한 크기의 로컬 TRS 배열입니다. 바인드 기준의 차분 포즈나 스키닝 행렬이 아닙니다.
- `ToMatrix()`는 기존 FTransform과 같은 행벡터 규약입니다. 계층 누적은 `Local * ParentComponent`, 스키닝은 기존 `InverseBindPose * ComponentSpace`를 유지합니다.

애니메이션의 최종 Quaternion 포즈를 행렬로 직접 변환합니다. 기존 Get/SetBoneLocalTransform의 Euler API는 수동 편집 어댑터로 유지하되 매 프레임 평가 경로에서 Quaternion→Euler→Quaternion 왕복을 하지 않습니다. 애니메이션 모드에서는 평가 포즈가 우선하고, 수동 본 편집은 애니메이션을 비활성화한 상태에서 사용합니다.

## 4. A → B/D: 데이터와 샘플링

`UAnimSequence::GetAnimationPose(OutPose, Context)`가 유일한 클립 포즈 샘플링 진입점입니다. 시간 진행·루프·이벤트 발생은 하지 않습니다. 유효한 Skeleton에서 샘플링 실패 시 바인드 포즈를 반환하고 false, Skeleton 자체가 없으면 빈 포즈와 false를 반환합니다.

| 항목 | 규칙 |
|---|---|
| 베이크 시간 | 0부터 30 FPS 기본 간격, 마지막에 정확한 PlayLength 포함 |
| NumberOfKeys | SampleTimes.Num(), 길이 0도 시각 0의 키 하나 |
| NumberOfFrames | Max(NumberOfKeys - 1, 0), 시간 구간 수 |
| FrameRate | 명목 베이크 주파수, 양수 분자/분모 |
| 끝의 짧은 구간 | 허용, 실제 SampleTimes로 보간 |
| 각 성분의 키 개수 | 0·1·NumberOfKeys 중 하나만 허용 |
| 0개/1개 키 | 바인드 성분/상수 성분 |
| 위치·스케일/회전 | Lerp/정규화된 최단 경로 Slerp |
| 외부 시간 | 유한한 값은 [0, PlayLength]로 Clamp, NaN/Inf는 실패 |
| 데이터 검증 | 유한값·시간 오름차순·끝 시각·키 개수·Quaternion 유효성 검증 |

**이전 대화의 '프레임 수=저장 샘플 개수'는 여기서 수정합니다.** LMS/언리얼처럼 프레임 구간 수와 키 수를 구분합니다. PlayLength는 별도 저장하므로 `Frames / FPS`로 끝 시각을 추정하지 않습니다.

UAnimDataModel은 UAnimSequenceBase가 소유하는 내부 데이터입니다. 별도 자산 경로를 갖지 않고 시퀀스 파일 안에 저장합니다. SetData는 전체 검증 성공 후 교체하며 실패하면 기존 데이터를 보존합니다. 런타임 재생 중에는 데이터와 Skeleton을 변경하지 않습니다.

## 5. B → C/D: Update, Evaluate, 재생 API

NativeInitializeAnimation에서 노드를 연결한 뒤 RootNode를 초기화합니다. UpdateAnimation은 NativeUpdateAnimation으로 입력/상태를 갱신하고 RootNode.Update를 호출합니다. EvaluateAnimation은 RootNode.Evaluate로 포즈만 계산합니다.

- `PlayAnimation`은 SingleNode 모드로 전환하고 자산 지정→방향별 Restart→재생을 수행합니다. 실패 시 기존 모드/자산을 보존합니다.
- `Play`는 현재 시각에서 재개합니다. `Stop`은 일시정지이며 포즈와 활성 NotifyState를 유지합니다. State Tick과 Root Motion은 발생하지 않습니다.
- `Restart`는 기존 PlaybackId를 중단하고 새 ID를 발급합니다. PlayRate가 음수면 Duration, 그 외에는 0에서 시작합니다.
- `SetPosition`은 조용한 Seek입니다. 활성 State에는 중단 End를 보내고 Root Motion 누적을 버립니다. 이동 시점에는 Trigger/Begin을 생성하지 않고, 다음 재생 Update에서 포함된 State를 활성화합니다.
- `SetPlayRate`는 시각을 바꾸지 않습니다. 0은 시간 정지입니다. 방향 전환 시 기존 종료 상태를 재판정하고 새 방향으로 재개할 수 있게 합니다.
- 비반복 끝 도달 시 HasFinished=true, 재생은 멈추고 끝 포즈 유지. Seek/Restart/자산 교체는 종료 상태를 재설정합니다. 길이 0은 유효한 Update 한 번 후 종료하며 반복시키지 않습니다.
- SingleNode 제어를 CustomInstance 모드에서 호출하면 무효 처리/실패로 알립니다. CustomInstance의 상태는 C의 API로만 변경합니다.
- null 자산은 해제로 처리합니다. 기존 State End를 전달하고 바인드 포즈로 돌아갑니다.

**애니메이션 진행은 언리얼과 같은 TickPose 구조입니다.** `TickPose(DeltaTime, bNeedsValidRootMotion)`는 한 월드 프레임(`UWorld::GetFrameCounter`)에 한 번만 동작하고, 같은 프레임의 두 번째 호출은 무시합니다. Evaluate/RefreshAnimationPose는 다음 Update 전까지 여러 번 호출해도 안전합니다.

일반 컴포넌트는 TickComponent가 `ShouldTickPose()`를 확인하고 스스로 TickPose를 부릅니다. Character와 Viewer는 `SetOnlyAllowAutonomousTickPose(true)`로 자동 진행을 끄고 아래 순서로 직접 호출합니다. 포즈 갱신과 Notify 전달은 두 경우 모두 TickComponent가 수행합니다.

```cpp
// Character 또는 Viewer가 직접 진행하는 경우
Mesh->TickPose(DeltaSeconds, /*bNeedsValidRootMotion*/ true);

// Character만 소비합니다. Viewer는 Actor 이동 없이 포즈를 미리 봅니다.
const FRootMotionMovementParams Motion = Mesh->ConsumeRootMotion();
ApplyMovementWithCollision(Motion);

// 이후 Mesh의 TickComponent: 포즈 갱신(Evaluate 또는 보간) → Notify 전달 → 본 업로드
```

**Update Rate 최적화**는 `FAnimUpdateRateParameters`가 담당합니다. `UpdateRate` N은 N프레임에 한 번만 Update하고, `EvaluationRate` N은 N프레임에 한 번만 Evaluate합니다(UpdateRate의 배수로 맞춥니다). 건너뛴 Update의 시간은 모았다가 다음 Update에 더하므로 재생 속도는 같습니다. `bNeedsValidRootMotion`이 true면 Update를 건너뛰지 않습니다. `bInterpolateSkippedFrames`를 켜면 Evaluate를 건너뛴 프레임에 마지막 평가 포즈 쪽으로 보간합니다. 컴포넌트의 `bEnableUpdateRateOptimizations`가 꺼져 있으면(기본값) 매 프레임 Update/Evaluate합니다. Notify와 Root Motion은 Update한 프레임에만 발생합니다.

이 호출 순서의 ApplyMovementWithCollision은 C 구현을 나타내는 예시이며 기존 함수가 아닙니다. C가 입력/접지 정보를 TickPose 전에 넣고, 이동/Notify로 발생한 다음 상태 요청은 다음 Update에서 소비합니다. 콜백 중 재진입 업데이트는 금지합니다.

## 6. B–C: 상태 머신, 블렌딩, Root Motion

FAnimNode_StateMachine의 기계적 상태 전환/포즈 전환은 C가 구현하고 B의 블렌딩 함수를 사용합니다. 공격·피격·점프 우선순위는 UCharacterAnimInstance 또는 Lua에 둡니다. Lua가 노드를 생성·삭제하거나 직접 Evaluate하지 않습니다.

- 상태 이름: Locomotion, Attack, Hit, JumpStart, JumpLoop, JumpLand.
- 상태 진입 시 bRestart=true로 노드를 Reset합니다. 같은 상태 반복 Hit도 재시작하고, 단순 유지 중에는 SetState를 다시 호출하지 않습니다.
- 종료 조회는 현재 상태의 AssetPlayer를 조회합니다. 초기 버전의 상태 루트는 SequencePlayer 또는 BlendSpacePlayer로 제한해 종료 의미를 명확히 합니다.
- 기본 전환 0.15초, Hit 진입 0.05초. 전환 출발 포즈를 스냅샷으로 유지하고 새 상태만 Update합니다. 전환 중 재전환 시 현재 혼합 결과를 다시 스냅샷으로 잡습니다.
- Attack 중 Hit 우선, 중복 Attack 버림, 공중 Attack 금지, 공중 Hit 허용. 점프 착지는 실제 이동/충돌 결과로 결정합니다.
- RequestJump는 애니메이션 요청일 뿐입니다. C가 접지 및 점프 허용을 판정하고 실제 상승 속도를 부여한 뒤 성공한 점프만 전달합니다.
- Lua에는 입력 조회·요청·SetState·GetCurrentState·IsCurrentStateFinished를 바인딩합니다. 초기 정책은 스크립트 오류/재로드 시 활성 재생을 중단하고 C++ 정책의 접지에 맞는 기본 상태로 재초기화합니다.

BlendSpace1D는 X 오름차순으로 정렬하고 동일 X는 거부합니다. 범위 밖 입력은 끝 샘플로 Clamp합니다. 공통 위상 P를 유지하며 유효 길이 L=Σ(Weight×Length), `P += DeltaSeconds×PlayRate/L`로 진행합니다. 각 클립은 P×자기 길이로 샘플링합니다. 입력 X가 바뀌어도 P는 유지합니다. 한 샘플만 있어도 유효하며 길이 0 시퀀스는 BlendSpace 등록에서 거부합니다. GetCurrentAssetLength는 현재 L, GetCurrentAssetTime은 P×L입니다.

Root Motion은 B가 SampleRootTransform을 이용해 루프별 구간 변화량을 시간 순서로 합성합니다. 역재생은 역방향 변화량을 사용합니다. 구간 이동을 단순 벡터 합산해서 회전 중 이동 방향을 잃지 않도록 합니다. 블렌딩은 최종 포즈 가중치와 같은 가중치를 쓰며, Root Motion이 없는 쪽은 항등 이동입니다.

추출 여부는 언리얼처럼 두 군데서 정합니다. 시퀀스 자산의 `bEnableRootMotion`(기본값 꺼짐)이 "이 클립의 루트 움직임을 추출해도 된다"를, `UAnimInstance::RootMotionMode`가 "이 캐릭터가 루트 움직임을 어떻게 다루는가"를 뜻합니다. 자산이 꺼져 있으면 모드와 무관하게 루트 본은 포즈 안에서 그대로 움직이고 그 클립의 이동량은 없음(항등)입니다. BlendSpace는 샘플마다 따로 판단합니다.

`ERootMotionMode`는 세 가지입니다(몽타주가 없어 `RootMotionFromMontagesOnly`는 두지 않습니다).

- `NoRootMotionExtraction`(기본값): 추출하지 않습니다. 루트 본이 포즈 안에서 움직입니다.
- `IgnoreRootMotion`: 루트를 고정하지만 이동량은 Update마다 버립니다(제자리 재생).
- `RootMotionFromEverything`: 이동량을 누적합니다. Character는 `SetOnlyAllowAutonomousTickPose(true)`로 직접 `TickPose`한 뒤 `ConsumeRootMotion`으로 꺼내 충돌 이동에 씁니다. 소비자가 없어 메시가 스스로 Tick하면, 게임 월드(Game/PIE)에서는 메시 컴포넌트가 이동량을 월드 공간으로 바꿔 소유 액터의 루트에 직접 적용합니다(충돌 처리 없음, Update를 건너뛰지 않음). 에디터 월드에서는 액터를 움직이지 않습니다.

모드의 원본은 AnimInstance입니다. 파생 클래스가 생성자에서 기본값을 정할 수 있고, 인스턴스는 메시·자산·모드가 바뀔 때마다 다시 만들어지므로 컴포넌트가 인스턴스의 UPROPERTY 값을 보관했다가 새 인스턴스(같은 클래스)에 되돌려 넣습니다. 씬 파일에는 컴포넌트의 `AnimInstanceSettings` 필드(`Class`, `Properties`)로 저장합니다. 예전 씬의 컴포넌트 `bEnableRootMotion=true`는 로드 시 `IgnoreRootMotion`으로 옮깁니다. 편집은 Details 패널의 AnimInstance 섹션에서 합니다.

Root Lock은 언리얼과 같이 시퀀스 자산마다 `ERootMotionRootLock`(RefPose 기본값 / AnimFirstFrame / Zero)으로 고르고, 루트 본 변환 전체(이동·회전·스케일)를 그 기준으로 고정합니다. Root Lock은 `.anim` 버전 2, `bEnableRootMotion`은 버전 3에서 추가했으며, 이전 버전 파일은 각각 RefPose와 꺼짐으로 읽습니다. B의 이동량 추출도 같은 기준 L을 써서 `L · Start⁻¹ · End · L⁻¹`(이동·회전 전체, 스케일 제외)을 돌려줍니다. 수평 이동·yaw만 쓸지는 소비자인 C가 정하고(`DecomposeSwingTwistZ` 사용 가능), 수직 점프는 C가 담당합니다. 포즈를 실제로 잠근 경우에만 이동량을 생성합니다. 상태 전환의 고정된 출발 포즈는 Root Motion도 항등이며, 목적 상태 이동량은 전환 가중치를 반영합니다.

전달 공간은 Mesh Component 로컬입니다. C는 컴포넌트의 상대 회전·스케일까지 고려해 월드 이동으로 변환한 뒤 Actor 충돌 이동에 적용합니다. bHasRootMotion인 Update는 입력 수평 이동을 대체하고 수직 이동은 계속합니다. 이동량은 언리얼처럼 소비할 때까지 여러 Update에 걸쳐 시간 순서로 누적하고, `ConsumeRootMotion`이 누적분 전체를 돌려준 뒤 비웁니다. 재소비하거나 쌓인 것이 없으면 항등값을 반환합니다. 소비하지 않으면 계속 쌓이므로 Root Motion을 켠 소유자는 Update한 프레임마다 소비해야 합니다. Seek와 Root Motion 끄기는 누적분을 버립니다.

## 7. B–D: 재생 구간과 Notify

FAnimPlaybackRecord는 임시 재생 상태이고 FAnimNotifyEvent는 저장 자산 데이터입니다. 둘을 같은 구조체로 사용하지 않습니다. Record는 Update마다 생성하고 인스턴스가 다음 Update까지 보관합니다.

- PlaybackId는 AnimInstance 안에서 유일하며 Restart마다 새로 발급합니다. 서로 다른 플레이어가 같은 클립을 재생해도 이벤트 수명을 구분합니다. 전역 추적이 필요하면 AnimInstance와 PlaybackId 쌍을 키로 사용합니다.
- Segment는 루프 경계를 넘지 않습니다. Start/End와 방향을 함께 기록하고, End는 포함합니다. Start는 bIncludeStart가 true일 때만 포함합니다.
- Forward 일반 구간은 (Start, End], Reverse는 [End, Start)입니다. 정방향/역방향 재생 진입점은 길이 0인 포함 구간으로 한 번 기록할 수 있습니다. 단순 DeltaSeconds=0에서는 새 이벤트를 만들지 않습니다.
- 루프를 여러 번 통과하면 실제 순서대로 모든 Segment를 전달합니다. 경계의 원래 끝점과 다음 주기의 진입점은 별개의 방문입니다. 정확히 끝나는 Update에서도 새 주기 진입을 한 번 기록하고 다음 Update는 그 시작점을 다시 포함하지 않습니다.
- Notify는 [0, Duration] 내에 저장합니다. 0과 Duration의 서로 다른 EventId는 서로 다른 이벤트이며 둘 다 발생할 수 있습니다. 같은 의미의 루프 경계 이벤트는 0에만 배치하도록 UI에서 안내합니다. **이전 제안의 'Duration 이벤트를 0으로 자동 저장 변경'은 폐기합니다.** 같은 클립의 비반복 재생 의미를 보존하기 위해서입니다.
- NotifyState는 [TriggerTime, TriggerTime+Duration)이며 루프 경계를 넘는 저장은 거부합니다. 큰 DeltaTime으로 전체를 통과해도 Begin→Tick→End를 전달합니다. Tick 시간은 실제 겹친 벽시계 시간이며 PlayRate의 절댓값을 반영합니다.
- 한 Update에서 여러 주기를 방문하면 같은 EventId도 방문마다 발생합니다. 단순 `(UpdateId, EventId)`만으로 중복 제거하지 않습니다. 중복 방지는 Record 처리 및 Dispatch를 한 번만 수행하는 방식으로 합니다.
- Interrupt/Seek/재시작/자산 교체/해제는 활성 State End를 정확히 한 번 발생시킵니다. 이벤트는 큐에 복사하고 수신 객체가 살아 있을 때 전달한 뒤 참조를 해제합니다.
- 전환 중에는 새 상태만 Notify를 생성합니다. BlendSpace는 최대 가중치 샘플만 생성하고 동률은 정렬된 앞 샘플입니다. 대표 샘플 교체 시 이전 State를 종료하고 새 샘플의 현재 시각에 포함된 State를 활성화하되 과거 일회성 이벤트를 소급 실행하지 않습니다.

전달 경로는 `UAnimInstance::TriggerAnimNotifies → FAnimNotifyQueue::Dispatch → USkeletalMeshComponent::HandleAnimNotify → Owner->HandleAnimNotify`입니다. AActor 기본 구현은 no-op이며 Character가 재정의합니다. PreviewScene에서는 Actor의 게임 동작을 실행하지 않고 Viewer 표시만 갱신합니다. 평가 중 배열 변경은 금지하고 Viewer의 Notify 편집은 재생 일시정지·활성 State 중단 후 수행합니다.

## 8. 저장, Reflection, 수명

자산 확장자는 `.skeleton`, `.anim`, `.blendspace1d`로 제안합니다. AssetManager의 경로 정규화와 GetAssetByPath<T>는 재사용하고 EAssetType·스캔·로드 분기·Content Drawer 선택기를 추가합니다. 저장 실패를 확인할 수 있게 FAnimationAssetIO는 bool+OutError를 반환합니다.

파일은 4바이트 종류 식별자(SKL1/ANM1/BS11), uint32 버전(초기 1, Sequence는 RootMotionRootLock과 bEnableRootMotion을 추가한 3), little-endian 필드별 직렬화를 사용합니다. FString은 UTF-8 길이+바이트, 배열은 개수+요소입니다. C++ 구조체 메모리를 그대로 fwrite하지 않습니다. 배열 크기와 남은 파일 바이트를 검사하고 지원하지 않는 버전은 거부합니다.

Skeleton은 기준 본/포즈, Sequence는 Skeleton 상대 경로·본 스키마 확인 정보·모델·Notify·다음 EventId, BlendSpace는 Skeleton 상대 경로·시퀀스 상대 경로·X를 저장합니다. 스키마 확인 정보는 순서 있는 본 이름·부모 관계와 바인드 포즈이며 float 포즈 비교 허용오차는 아래 검증 기준을 사용합니다. 주소·FName 인덱스·실행 포인터는 저장하지 않습니다. 로드는 임시 데이터 전체 검증 후 기존 자산에 반영합니다.

Reflection 기본 대상은 컴포넌트의 AnimationMode, AnimationAsset, PlayRate, bLooping, bAutoPlay, AnimInstance의 RootMotionMode(컴포넌트가 AnimInstanceSettings로 대신 저장)와 C의 클립/BlendSpace 참조입니다. UPROPERTY와 기존 float/bool/enum/object property를 사용합니다. UClass*는 현재 자산 경로 직렬화 대상이 아니므로 AnimInstance 클래스는 등록된 클래스 이름 FString으로 저장하고 로드 시 UAnimInstance 파생 여부를 검증합니다.

배열/Quaternion/FName 트랙 데이터를 UPROPERTY에 무조건 붙이지 않습니다. 현재 Property.h의 타입 지원을 고려해 대용량 자산 데이터는 전용 IO로 저장하고 Notify 편집은 전용 UI를 씁니다. DataModel*은 자산 경로를 가진 외부 자산이 아니므로 일반 FObjectProperty로 저장하지 않습니다.

PlayRate/Loop 등의 영속 설정은 컴포넌트가 원본이며 Setter 및 에디터 변경 후 인스턴스에 적용합니다. 직렬화 로드 완료 후 메시→자산→설정→인스턴스 순으로 재초기화합니다. CurrentTime, PlaybackId, UpdateId, 활성 State, Root Motion은 저장하지 않습니다. 기존 BonePose 저장은 수동 포즈 모드에만 적용하고 애니메이션 모드에서 평가 결과를 덮어쓰지 않습니다.

설정 변경은 기존 UObject::PostEditChangeProperty에서 반영하고, 클래스 이름은 기존 FindClass로 해석합니다. 재생 도중 Root Motion 설정을 바꾸면 이전 누적 이동량을 폐기하고 새 설정으로 포즈를 재평가합니다. Viewer는 기본적으로 Root Motion 추출을 꺼서 원본 루트 움직임을 보여주며, 제자리 미리보기에서는 추출을 켜고 이동량을 폐기합니다.

자산은 AssetManager가 공유 관리하고 인스턴스에서 삭제하지 않습니다. AnimInstance는 컴포넌트가, DataModel은 Sequence가 소유하며 엔진 UObject 생성/정리 경로로 관리합니다. Outer를 지정했다는 이유만으로 자동 삭제된다고 가정하지 않습니다. RootNode/PoseLink는 비소유 포인터이며 C++ 인스턴스의 멤버 노드를 가리킵니다. 교체 전에 UninitializeAnimation→Notify End 전달→참조 해제→객체 정리 순서를 지킵니다.

## 9. D의 Viewer 연결

FAnimationSequenceEditor는 기존 FAssetEditor를 상속하고 PreviewScene의 USkeletalMeshComponent를 SingleNode/External 모드로 사용합니다. PreviewMesh는 같은 Skeleton과 호환되는 메시를 선택하도록 하며, 메시가 없어도 클립 정보/Notify 편집은 가능합니다.

- Play/Pause/Loop/PlayRate: 컴포넌트의 같은 API 사용.
- 스크럽: Stop→SetPosition→RefreshAnimationPose. 시간 진행/Root Motion/게임 Notify 없음.
- 프레임 이동: GetDataModel()->GetSampleTimes()의 인덱스를 이동. `Frame / FPS`로 마지막 시각을 계산하지 않음.
- Notify 추가/수정/삭제: UAnimSequenceBase API 사용 후 SaveSequence.
- CPU/GPU 전환: 기존 bUseGPUSkinning/RefreshSkinningMode 사용. 캐릭터와 열린 PreviewScene 모두 갱신하되 애니메이션 시각·인스턴스를 재생성하지 않음.
- Heatmap은 기존 본 인덱스와 SkinWeight로 표시하며 포즈 데이터 형식을 변경하지 않음.

## 10. 첫 통합과 검증 기준

1. A: Skeleton+Sequence 하나의 저장/로드와 GetAnimationPose를 제공.
2. B: SequencePlayer+SingleNodeInstance를 붙이고 Quaternion 포즈를 기존 스키닝으로 전달.
3. D: Viewer에서 동일 컴포넌트 API로 재생/스크럽/CPU·GPU 전환.
4. C: CharacterAnimInput과 상태별 노드를 연결하고 Attack→Hit→복귀 확인.
5. BlendSpace→Notify→역재생→점프/Lua/Root Motion/Reflection/Heatmap 순으로 확장.

| 검증 | 통과 조건 |
|---|---|
| 저장 전후 포즈 | 0·중간·끝·임의 시각에서 Translation 오차 ≤ 1e-4 cm, Scale ≤ 1e-5, 정규화 회전의 1-abs(dot) ≤ 1e-6 |
| 단일 키/누락/길이 0 | 바인드/상수 포즈, NaN·무한 반복 없음 |
| 2.5주기 진행 | 정·역방향 모두 최종 시각 및 모든 구간 순서 일치 |
| 정확한 경계 | 경계에 정확히 도달한 Update와 다음 Update 사이 중복 없음 |
| Evaluate 3회 | 시간·Notify 수·Root Motion 소비량 변화 없음 |
| Root Motion 2회 소비 | 첫 호출만 유효, 두 번째 항등값 |
| 교체/해제/피격 중단 | 활성 State End 한 번, 이전 자산 포인터 참조 없음 |
| Reflection 왕복 | 자산 경로·음수 PlayRate·Loop 복원, 실행 상태 새로 초기화 |
| CPU/GPU 전환 | 시각/최종 본 행렬 유지, 정점·법선·그림자·Bounds·피킹 비교 |

## 참고한 소스

- [LMS Week11: Let's go, move!](https://jungle-lms.krafton.com/learning/1857): 실제 페이지의 클래스/트랙/노드/Notify 예제 확인.
- Hitori: Source/Runtime/Math/Transform.h, EngineMath.h, Render/SkeletalMeshData.h, SkeletalMesh.h, SkeletalMeshObject.cpp.
- Hitori: Source/Runtime/Components/SkeletalMeshComponent.h/.cpp, SkinnedMeshComponent.h/.cpp.
- Hitori: Source/Runtime/Asset/AssetManager.h, UObject/Property.h/.cpp, Serialization/Formatter/JsonArchiveInputFormatter.cpp, JsonArchiveOutputFormatter.cpp.
- Hitori: Source/Editor/Asset/FbxImporter/FbxImporter.h/.cpp, AssetEditor/AssetEditor.h, AssetEditor/EditorManager.h.
- 로컬 UnrealEngine: Engine/Source/Runtime/Engine/Classes/Animation/AnimationAsset.h, AnimSequenceBase.h, AnimSequence.h, AnimData/AnimDataModel.h, AnimInstance.h, AnimSingleNodeInstance.h, AnimNodeBase.h.

UnrealEngine 소스는 C:/Users/JUNGLE/Desktop/Jungle/UnrealEngine에서 읽었습니다. 위 설계는 해당 소스의 역할 분리를 참고한 자체 명세이며 UE와의 소스/ABI 호환성을 목표로 하지 않습니다.
