-- extends CharacterBody3D

local Input = game:GetService("UserInputService")
local player = {}
local moveSpeed = 5.5
local jumpSpeed = 5.0

function player._ready()
	local title = script:get_node("HUD/Controls")
	local intro = TweenService:Create(title, 0.35, { position = Vector2.new(18, 16) })
	intro:Play()
end

function player._physics_process(delta: number)
	local move = Input:GetVector("move_left", "move_right", "move_forward", "move_back")
	local verticalSpeed = script.velocity.y

	if not script:is_on_floor() then
		verticalSpeed += script:get_gravity().y * delta
	elseif Input:IsActionJustPressed("jump") then
		verticalSpeed = jumpSpeed
	end

	script.velocity = Vector3.new(move.x * moveSpeed, verticalSpeed, move.y * moveSpeed)
	script:move_and_slide()
end

return player
