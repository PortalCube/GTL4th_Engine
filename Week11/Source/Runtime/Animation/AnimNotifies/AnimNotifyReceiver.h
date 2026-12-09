#pragma once

#include <functional>

class AActor;
class UAnimInstance;
class USkeletalMeshComponent;
struct FAnimNotifyContext;

using FActorAnimNotifyReceiver = std::function<void(USkeletalMeshComponent&, const FAnimNotifyContext&)>;

void BindActorAnimNotify(AActor& Actor, FActorAnimNotifyReceiver Receiver);
void UnbindActorAnimNotify(const AActor& Actor);
void DispatchActorAnimNotify(AActor& Actor, USkeletalMeshComponent& Component, const FAnimNotifyContext& Context);
void FlushAnimNotifyStates(UAnimInstance& Instance);
