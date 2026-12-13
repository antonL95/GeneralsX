#pragma once

#include "Common/GameType.h"
#include "W3DDevice/GameClient/RetailEffectDraw.h"
#include "WW3D2/RenderDevice.h"
#include "WW3D2/RenderHeldArrays.h"
#include "WW3D2/dx8renderer.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

class SceneClass;
class W3DLayerTextures;

struct W3DLayerBufferTwin
{
	Render::BufferId id;
	bool index = false;
	std::uint32_t bytes = 0;
	unsigned createdFrame = 0;
	std::string creator;
	std::map<std::uint32_t, std::uint32_t> written;
	std::vector<std::uint8_t> staging;
	std::uint64_t drawnFrame = 0;
};

struct W3DLayerTransientWriter
{
	const char *route = "";
	std::uint64_t spans = 0;
	std::uint64_t sameSpans = 0;
	std::uint64_t sameBytes = 0;
	std::uint64_t bytes = 0;
	std::uint64_t calls = 0;
};

struct W3DLayerBufferTotals
{
	std::uint64_t observed = 0;
	std::uint64_t created = 0;
	std::uint64_t released = 0;
	std::uint64_t live = 0;
	std::uint64_t waiting = 0;
	std::uint64_t liveBytes = 0;
	std::uint64_t dynamic = 0;
	std::uint64_t failed = 0;
	std::uint64_t writes = 0;
	std::uint64_t writtenBytes = 0;
	std::uint64_t ignoredWrites = 0;
	std::uint64_t dynamicVertexWrites = 0;
	std::uint64_t dynamicVertexBytes = 0;
	std::uint64_t dynamicIndexWrites = 0;
	std::uint64_t dynamicIndexBytes = 0;
	std::uint64_t dynamicCopiedBytes = 0;
	std::uint64_t dynamicOutsideFrame = 0;
	std::uint64_t dynamicFailed = 0;
	std::uint64_t writtenInFrame = 0;
	std::uint64_t rewrittenAfterDrawn = 0;
	std::uint64_t rewrittenOverlapping = 0;
	std::uint64_t rewrittenAppending = 0;
};

struct W3DLayerBufferAudit
{
	std::uint64_t buffers = 0;
	std::uint64_t checked = 0;
	std::uint64_t matched = 0;
	std::uint64_t mismatched = 0;
	std::uint64_t noTwin = 0;
	std::uint64_t ranges = 0;
	std::uint64_t bytes = 0;
	std::uint64_t lockFailed = 0;
	std::uint64_t readbackFailed = 0;
	std::uint64_t printed = 0;
	unsigned frame = 0;
};

void Mark_Written(std::map<std::uint32_t, std::uint32_t> &written, std::uint32_t offset, std::uint32_t bytes);
struct W3DLayerRigidFrame
{
	std::uint64_t draws = 0;
	std::uint64_t drawnBytes = 0;
	std::uint64_t created = 0;
	std::uint64_t same = 0;
	std::uint64_t replaced = 0;
	std::uint64_t fallback = 0;
	std::uint64_t failed = 0;
	std::uint64_t outsideFrame = 0;
	std::uint64_t drift = 0;
	std::uint64_t temporaryDraws = 0;
	std::uint64_t temporaryBytes = 0;
	std::set<std::uint64_t> meshes;
};

struct W3DLayerRigidCopy
{
	std::string mesh;
	std::vector<std::uint8_t> vertices;
	std::vector<std::uint8_t> indices;
};

struct W3DLayerRigidHash
{
	std::uint64_t generation = 0;
	std::uint64_t hash = 0;
	unsigned frame = 0;
};

struct W3DLayerMeshTwin
{
	Render::BufferId vertices;
	Render::BufferId indices;
	unsigned fvf = 0;
	unsigned indexCount = 0;
	W3DMeshRegistration registration;
	std::vector<std::uint16_t> indexData;
};

struct W3DLayerDynamicWrite
{
	Render::TransientAllocation allocation;
	unsigned bytes = 0;
};

struct W3DLayerMeshPrewarmCounts
{
	unsigned models = 0;
	unsigned attached = 0;
	unsigned late = 0;
	unsigned unavailable = 0;
	unsigned bufferUploads = 0;
	std::uint64_t bufferBytes = 0;
	std::uint64_t textureUploads = 0;
	std::uint64_t textureBytes = 0;
	std::uint64_t uploadsSubmitted = 0;
};

bool Overlaps_Written(const std::map<std::uint32_t, std::uint32_t> &written, std::uint32_t offset, std::uint32_t bytes);

class W3DLayerBuffers final : public DX8BufferObserver, public W3DMeshObserver, public RetailFX::RigidMeshObserver,
	public RetailFX::HeldArrayObserver
{
public:
	W3DLayerBuffers(Render::Device &device, W3DLayerTextures &textures);
	~W3DLayerBuffers();
	W3DLayerBuffers(const W3DLayerBuffers &) = delete;
	W3DLayerBuffers &operator=(const W3DLayerBuffers &) = delete;

	void Buffer_Created(const void *buffer, bool index, unsigned bytes, bool dynamic) override;
	void Buffer_Written(const void *buffer, unsigned offset, unsigned bytes, const void *data) override;
	void Buffer_Released(const void *buffer) override;
	void Dynamic_Written(bool index, const void *buffer, unsigned first, unsigned bytes, const void *data,
		const void *caller) override;
	void User_Pointer_Drawn(const char *writer, const UserPointerSpan *vertices, unsigned vertexSpans,
		const UserPointerSpan *indices, unsigned indexSpans) override;
	void Buffer_Drawn(const void *buffer) override;
	void Mesh_Registered(MeshModelClass &model) override;
	void Mesh_Unregistered(const MeshModelClass &model) override;
	void Mesh_Registrations_Invalidated() override;
	struct PreloadTotals
	{
		std::uint64_t meshes = 0;
		std::uint64_t textures = 0;
		std::uint64_t buffers = 0;
	};
	void Prewarm_Mesh(MeshModelClass &model);
	void Prewarm_Texture(TextureClass &texture);
	void Prewarm_Render_Object(RenderObjClass &object);
	bool Has_Map_Mesh_Bindings() const { return MapMeshBindings; }
	bool Has_Prepared_Mesh(const MeshModelClass &model) const { return MeshTwins.contains(&model); }
	const PreloadTotals &Preload_Totals() const { return PreloadSums; }
	void Prewarm_Map_Meshes(SceneClass &scene, unsigned frame);
	void Reset_Map_Meshes();
	const W3DLayerMeshTwin *Find_Mesh(const MeshModelClass &model) const;
	const W3DLayerDynamicWrite *Find_Dynamic_Vertex_Write(const void *buffer, unsigned first) const;
	const W3DLayerDynamicWrite *Find_Dynamic_Index_Write(const void *buffer, unsigned first) const;
	Render::BufferId Find_Held_Vertex(std::uint64_t serial) const { return Held.Vertex_Buffer(serial); }
	Render::BufferId Find_Held_Index(std::uint64_t serial) const { return Held.Index_Buffer(serial); }
	Render::BufferId Find_Rigid_Vertex(std::uint64_t serial) const { return Rigid.Vertex_Buffer(serial); }
	Render::BufferId Find_Rigid_Index(std::uint64_t serial) const { return Rigid.Index_Buffer(serial); }

	void Set_Frame(unsigned frame) { Frame = frame; }
	void Set_In_Frame(bool inFrame);
	bool Rigid_Prepare(const RetailFX::RigidMeshDraw &draw) override;
	void Rigid_Drawn(const RetailFX::RigidMeshDraw &draw) override;
	void Rigid_Temporary_Drawn(std::uint64_t bytes) override;
	void Rigid_Released(std::uint64_t serial) override;
	bool Held_Prepare(std::uint64_t serial, std::uint64_t generation, const char *name, const void *vertices,
		std::uint32_t vertexBytes, const void *indices, std::uint32_t indexBytes) override;
	void Held_Drawn(std::uint64_t serial, const char *name, std::uint64_t bytes) override;
	void Held_Released(std::uint64_t serial) override;
	const W3DLayerBufferTwin *Find(const void *buffer) const;
	Render::BufferId Bind(const void *buffer);
	void Bind_All();
	W3DLayerBufferTotals Counts() const { return Totals; }
	void Print_Counts(unsigned frame);
	W3DLayerBufferAudit Audit(unsigned frame);

private:
	Render::Device &Layer;
	W3DLayerTextures &Textures;
	std::unordered_map<const MeshModelClass *, W3DLayerMeshTwin> MeshTwins;
	std::vector<ObjectID> PendingMapCastles;
	std::map<std::pair<const void *, unsigned>, W3DLayerDynamicWrite> DynamicVertexWrites;
	std::map<std::pair<const void *, unsigned>, W3DLayerDynamicWrite> DynamicIndexWrites;
	W3DLayerMeshPrewarmCounts MeshPrewarmCounts;
	bool MapMeshBindings = false;
	bool LoadPrewarm = false;
	void Bind_Texture_Twin(TextureClass &texture);
	PreloadTotals PreloadSums;
	bool FirstMapFrame = false;
	bool SkipMeshPrewarm = false;
	bool AuditMeshPrewarm = false;
	void Prepare_Mesh(MeshModelClass &model);
	void Prewarm_Unpacked_Map_Castles(SceneClass &scene, unsigned frame);
	void Print_Mesh_Prewarm(const char *phase, unsigned frame) const;
	std::unordered_map<const void *, W3DLayerBufferTwin> Twins;
	W3DLayerBufferTotals Totals;
	W3DLayerBufferTotals FrameStart;
	bool TagCreators = false;
	bool MirrorAll = false;
	bool Create_Twin(W3DLayerBufferTwin &twin);
	unsigned Frame = 0;
	bool InFrame = false;
	std::uint64_t FrameSerial = 1;
	std::map<std::string, std::uint64_t> OverlappingCreators;
	std::map<std::string, std::uint64_t> AppendingCreators;
	std::map<std::string, std::uint64_t> InFrameCreators;
	std::map<std::string, std::uint64_t> FrameInFrameCreators;
	std::map<std::string, W3DLayerTransientWriter> FrameWriters;
	std::map<std::string, W3DLayerTransientWriter> ReflectionWriters;
	W3DLayerTransientWriter &Count_Writer(const std::string &name, const char *route, std::uint64_t bytes);
	std::map<const void *, std::string> CallerNames;
	bool CountWriters = false;
	bool HashWriters = false;
	unsigned ForcedTrimEvery = 0;
	void Trim_Held();
	std::map<std::string, std::vector<std::uint64_t>> PreviousSpanHashes;
	std::map<std::string, std::vector<std::uint64_t>> FrameSpanHashes;
	const std::string &Caller_Name(const void *caller);
	void Hash_Span(const std::string &writer, W3DLayerTransientWriter &entry, const void *data, std::size_t bytes);
	Render::HeldArrays Rigid;
	W3DLayerRigidFrame RigidFrame;
	std::map<std::uint64_t, W3DLayerRigidCopy> RigidCopies;
	std::map<std::uint64_t, W3DLayerRigidHash> RigidHashes;
	std::mutex RigidReleaseLock;
	std::vector<std::uint64_t> RigidReleases;
	void Drain_Rigid_Releases();
	void Audit_Rigid(unsigned frame);
	Render::HeldArrays Held;
	W3DLayerRigidFrame HeldFrame;
	std::map<std::uint64_t, W3DLayerRigidCopy> HeldCopies;
	std::vector<std::uint64_t> HeldReleases;
	void Audit_Held(unsigned frame);
};
