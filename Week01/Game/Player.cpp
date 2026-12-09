#include "Player.h"
#include "GameWorld.h"
#include "Platform.h"
#include "InputManager.h"

void Player::Initialize(GameWorld& gameWorld, ResourceManager& resourceManager)
{
	m_gameWorld = &gameWorld;

	m_timePressedTime = 0.0f;
	m_facingRight = true;
	m_velocity = { 0.0f, 0.0f, 0.0f };
	m_scale = { 0.1f };


	// 플레이어에서 사용할 오디오 클립 로드
	m_jumpBeginAudioClip = resourceManager.GetAudioClip("AudioClip_JumpBegin");
	m_jumpEndAudioClip = resourceManager.GetAudioClip("AudioClip_JumpEnd");
	m_landingAudioClip = resourceManager.GetAudioClip("AudioClip_Landing");

	SetAnimation(resourceManager);
	m_spriteAnimator.SetAnimation(m_idleAnimation);
}

void Player::Update(float deltaTime)
{
	HandleInput(deltaTime);

	if (m_velocity.x > 0.0f)
	{
		m_facingRight = true;
	}
	else if (m_velocity.x < 0.0f)
	{
		m_facingRight = false;
	}

	// Apply gravity to the player's velocity
	if (!m_currentPlatform)
	{
		m_velocity.y -= GravityScale * deltaTime;
	}
	else {
		m_velocity += m_currentPlatform->GetVelocity();
	}

	m_location += m_velocity * deltaTime;

	// Handle platform collisions

	std::shared_ptr<Platform> backupPlatform = m_currentPlatform;
	m_currentPlatform = nullptr;
	for (auto& platform : m_gameWorld->platforms)
	{
		// Skip inactive platforms
		if (!platform->IsActive())
		{
			continue;
		}

		if (!IsColliding(GetCollider(), platform->GetCollider()))
		{
			continue;
		}

		bool landed = HandleCollision(platform);

		if (landed)
		{
			if (!backupPlatform) 
			{
				m_audioPlayer.SetClip(m_landingAudioClip);
				m_audioPlayer.SetVolume(0.85f);
				//m_audioPlayer.Play();
			}

			m_currentPlatform = platform;
		}
	}

	m_dustAnimator.Update(deltaTime);
	m_spriteAnimator.Update(deltaTime);
}


void Player::GetTrajectory(int direction)
{
	// -1 왼쪽
	// 0 그냥 점프
	// 1 오른쪽

	Vec3f point = m_location;
	Vec3f velocity = m_velocity;
	 
	if (direction == -1)
	{
		velocity.x -= MaxJumpHorizontalVelocity;
	}
	else if (direction == 1)
	{
		velocity.x += MaxJumpHorizontalVelocity;
	}
	else
	{
		// velocity.x = m_velocity.x;
	}

	velocity.y = GetJumpPower();
 

	float timeSlice = 1.f / 60;
	float minX = m_location.x - 1.0f;
	float maxX = m_location.x + 1.0f;
	float minY = m_location.y - 1.0f;
	float maxY = m_location.y + 1.0f;

	for (int i = 0; i < 300; ++i)
	{
		velocity.y -= GravityScale * timeSlice;
		point += velocity * timeSlice;

		m_trajectoryPointList.push_back(point);

		if (point.x < minX || point.x > maxX || point.y < minY || point.y > maxY)
		{
			// 화면을 벗어난 지점
			break;
		}
	}
}

void Player::SetShowTrajectory(bool value)
{
	m_showTrajectory = value;
}

void Player::HandleInput(float deltaTime)
{
	if (m_velocity.y != 0.0f)
	{
		m_timePressedTime = 0.0f;
		SetPlayerState(PlayerState::Jump);
		return;
	}

	InputManager& io = InputManager::GetInstance();

	bool lockMove = true;

	m_trajectoryPointList.clear();

	if (io.GetKeyDown(VK_SPACE))
	{
		m_audioPlayer.SetClip(m_jumpBeginAudioClip);
		m_audioPlayer.SetVolume(0.75f);
		m_audioPlayer.Play();
		m_timePressedTime = 0.0f;
	}
	else if (io.GetKey(VK_SPACE))
	{
		SetPlayerState(PlayerState::Charge);
		m_timePressedTime += deltaTime;
		if (m_timePressedTime > MaxJumpPressedTime)
		{
			m_timePressedTime = MaxJumpPressedTime;
		}

		if (m_showTrajectory)
		{
			int dir = 0;

			if (io.GetKey(VK_LEFT))
			{
				dir = -1;
			}
			else if (io.GetKey(VK_RIGHT))
			{
				dir = 1;
			}

			GetTrajectory(dir);
		}
	}
	else if (io.GetKeyUp(VK_SPACE))
	{
		m_lastJumpPosition = m_location;
		m_dustAnimator.SetAnimation(m_dustAnimation);
		SetPlayerState(PlayerState::Jump);
	
		m_velocity.y = GetJumpPower();
		DispatchJumpEvent();
		m_timePressedTime = 0.0f;

		m_audioPlayer.SetClip(m_jumpEndAudioClip);
		m_audioPlayer.SetVolume(0.25f);
		m_audioPlayer.Play();

		if (io.GetKey(VK_LEFT))
		{
			m_velocity.x = -MaxJumpHorizontalVelocity;
		}
		else if (io.GetKey(VK_RIGHT))
		{
			m_velocity.x = MaxJumpHorizontalVelocity;
		}
		else
		{
			m_velocity.x = 0.0f;
		}
		return;
	}
	else
	{
		lockMove = false;
	}

	if (!lockMove)
	{
		if (io.GetKey(VK_LEFT))
		{
			SetPlayerState(PlayerState::Move);
			m_velocity.x = -MoveSpeed;
		}
		else if (io.GetKey(VK_RIGHT))
		{
			SetPlayerState(PlayerState::Move);
			m_velocity.x = MoveSpeed;
		}
		else
		{
			SetPlayerState(PlayerState::Idle);
			m_velocity.x = 0.0f;
		}
	}
	else {
		m_velocity.x = 0.0f;
	}
}

void Player::DispatchJumpEvent()
{
	for (auto& platform : m_gameWorld->platforms)
	{
		platform->HandlePlayerJump(*this);
	}
}

bool Player::HandleCollision(std::shared_ptr<Platform> platform)
{
	const AABB playerBox = GetCollider();
	const AABB platformBox = platform->GetCollider();

	float overlapX = min(playerBox.max.x, platformBox.max.x) - max(playerBox.min.x, platformBox.min.x);
	float overlapY = min(playerBox.max.y, platformBox.max.y) - max(playerBox.min.y, platformBox.min.y);

	if (overlapX <= 0.f || overlapY <= 0.f) 
	{
		return false;
	}

	const Vec3f playerCenter = GetCenterPosition();
	const Vec3f platformCenter = platform->GetLocation();

	bool landed = false;
	if (overlapX < overlapY) 
	{
		if (playerCenter.x < platformCenter.x) {
			m_location.x -= overlapX + ColliderBorderWidth;
		}
		else {
			m_location.x += overlapX - ColliderBorderWidth;
		}
		m_velocity.x *= -0.5f;
		m_velocity += platform->GetVelocity();
	}
	else 
	{
		Vec3f platformVelocity = platform->GetVelocity();

		if (playerCenter.y < platformCenter.y) {
			m_location.y -= overlapY + ColliderBorderWidth;

			if (m_velocity.y > platformVelocity.y)
			{
				m_velocity.y = platformVelocity.y;
			}
		}
		else {
			m_location.y += overlapY - ColliderBorderWidth;
			
			landed = true;
			m_velocity.y = 0.0f;
		}
	}

	platform->HandleCollided(*this); // Call HandleCollided on the platform

	return landed;
}

void Player::Render(Renderer& renderer)
{
	SpriteFrame currentFrame = m_spriteAnimator.GetCurrentFrame();
	
	Vec3f drawPos(m_location.x, m_location.y + m_scale.y * 0.5f, m_location.z);
	Vec3f drawScale = m_scale;
	drawScale.x *= m_facingRight ? 1.0f : -1.0f;
	renderer.DrawTexturedQuad(drawPos, drawScale, Color4f{ 1.0f, 1.0f, 1.0f, 1.0f }, currentFrame.texture, currentFrame.uvOffsetScale);
	
	if (m_dustAnimator.IsPlaying()) {
		Vec3f dustDrawPos(m_lastJumpPosition.x, m_lastJumpPosition.y + m_scale.y * 0.5f, m_lastJumpPosition.z);
		SpriteFrame currentDustFrame = m_dustAnimator.GetCurrentFrame();
		renderer.DrawTexturedQuad(dustDrawPos, drawScale, Color4f{ 1.0f, 1.0f, 1.0f, 1.0f }, currentDustFrame.texture, currentDustFrame.uvOffsetScale, D3D11_TEXTURE_ADDRESS_BORDER, D3D11_TEXTURE_ADDRESS_BORDER);
	}

	for (auto& item : m_trajectoryPointList)
	{
		renderer.DrawQuad(item, Vec3f(0.01f), Color4f(1.0f, 1.0f, 1.0f, 1.0f));
	}

	m_trajectoryPointList.clear();
}

void Player::SetAnimation(ResourceManager& resourceManager)
{
	const float uvScaleX = 24.0f / 80.0f;
	const float uvScaleY = 24.0f / 72.0f;

	m_idleAnimation.frames = {
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle0")->GetData(),
			{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle1")->GetData(),
			{ (25.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle2")->GetData(),
			{ (25.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle3")->GetData(),
			{ (25.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle4")->GetData(),
			{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle5")->GetData(),
			{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerIdle6")->GetData(),
			{ (23.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		}
	};

	m_idleAnimation.duration = 1.0f;
	m_idleAnimation.loop = true;

	resourceManager.LoadTexture2D("Texture_PlayerJump0", "Assets/Image/Player/jump_00.png");
	resourceManager.LoadTexture2D("Texture_PlayerJump1", "Assets/Image/Player/jump_01.png");

	m_jumpAnimation.frames = {
		{
			resourceManager.GetTexture2D("Texture_PlayerJump0")->GetData(),
			{ (27.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerJump1")->GetData(),
			{ (25.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		}
	};

	m_jumpAnimation.duration = 0.4f;
	m_jumpAnimation.loop = true;

	resourceManager.LoadTexture2D("Texture_PlayerMove0", "Assets/Image/Player/move_00.png");
	resourceManager.LoadTexture2D("Texture_PlayerMove1", "Assets/Image/Player/move_01.png");
	resourceManager.LoadTexture2D("Texture_PlayerMove2", "Assets/Image/Player/move_02.png");
	resourceManager.LoadTexture2D("Texture_PlayerMove3", "Assets/Image/Player/move_03.png");
	resourceManager.LoadTexture2D("Texture_PlayerMove4", "Assets/Image/Player/move_04.png");
	resourceManager.LoadTexture2D("Texture_PlayerMove5", "Assets/Image/Player/move_05.png");
	resourceManager.LoadTexture2D("Texture_PlayerMove6", "Assets/Image/Player/move_06.png");

	m_moveAnimation.frames = {
		{
			resourceManager.GetTexture2D("Texture_PlayerMove0")->GetData(),
			{ (24.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerMove1")->GetData(),
			{ (25.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerMove2")->GetData(),
			{ (25.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerMove3")->GetData(),
			{ (25.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerMove4")->GetData(),
			{ (25.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerMove5")->GetData(),
			{ (27.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerMove6")->GetData(),
			{ (26.0f - 3.0f) / 80.0f, 24.0f / 72.0f, uvScaleX, uvScaleY }
		}
	};

	m_moveAnimation.duration = 1.0f;
	m_moveAnimation.loop = true;

	resourceManager.LoadTexture2D("Texture_PlayerCharge0", "Assets/Image/Player/charge_00.png");
	resourceManager.LoadTexture2D("Texture_PlayerCharge1", "Assets/Image/Player/charge_01.png");

	m_chargeAnimation.frames = {
		{
			resourceManager.GetTexture2D("Texture_PlayerCharge0")->GetData(),
			{ (24.0f - 3.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
		{
			resourceManager.GetTexture2D("Texture_PlayerCharge1")->GetData(),
			{ (22.0f - 1.0f) / 80.0f,  24.0f / 72.0f, uvScaleX, uvScaleY }
		},
	};

	m_chargeAnimation.duration = 0.4f;
	m_chargeAnimation.loop = false;

	resourceManager.LoadTexture2D("Texture_Dust0", "Assets/Image/Player/dust_00.png");
	resourceManager.LoadTexture2D("Texture_Dust1", "Assets/Image/Player/dust_01.png");
	resourceManager.LoadTexture2D("Texture_Dust2", "Assets/Image/Player/dust_02.png");
	resourceManager.LoadTexture2D("Texture_Dust3", "Assets/Image/Player/dust_03.png");

	m_dustAnimation.frames = {
		{
			resourceManager.GetTexture2D("Texture_Dust0")->GetData(),
			{ 0.0f,  0.0f, 1.0f, 1.0f }
		},
		{
			resourceManager.GetTexture2D("Texture_Dust1")->GetData(),
			{ 0.0f,  0.0f, 1.0f, 1.0f }
		},
		{
			resourceManager.GetTexture2D("Texture_Dust2")->GetData(),
			{ 0.0f,  0.0f, 1.0f, 1.0f }
		},
		{
			resourceManager.GetTexture2D("Texture_Dust3")->GetData(),
			{ 0.0f,  0.0f, 1.0f, 1.0f }
		},
	};

	m_dustAnimation.duration = 0.15f;
	m_dustAnimation.loop = false;
}

void Player::SetPlayerState(const PlayerState newState)
{
	const PlayerState& prevState = m_state;

	if (prevState != newState)
	{
		switch (newState)
		{
		case PlayerState::Idle:
			m_spriteAnimator.SetAnimation(m_idleAnimation);
			break;
		case PlayerState::Move:
			m_spriteAnimator.SetAnimation(m_moveAnimation);
			break;
		case PlayerState::Charge:
			m_spriteAnimator.SetAnimation(m_chargeAnimation);
			break;
		case PlayerState::Jump:
			m_spriteAnimator.SetAnimation(m_jumpAnimation);
			break;
		}

		m_state = newState;
	}
}