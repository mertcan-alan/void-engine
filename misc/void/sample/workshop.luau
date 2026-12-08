-- extends Node2D

local behavior = {}
local artifact
local elapsed: number = 0
local ticked = false

function behavior._ready()
	artifact = script:get_node("Artifact")
	assert(artifact.name == "Artifact", "Luau could not resolve a node by path")
	local status = script:get_node("Status")
	status.text = "Luau çalışıyor · Artifact dönüşü aktif"
	print("VOID_SMOKE_READY", script.name)
end

function behavior._process(delta: number)
	elapsed += delta
	artifact.rotation = elapsed * 0.75
	if not ticked then
		assert(artifact.rotation ~= 0, "Luau could not update a node property")
		ticked = true
		print("VOID_SMOKE_PROCESS")
	end
end

return behavior
