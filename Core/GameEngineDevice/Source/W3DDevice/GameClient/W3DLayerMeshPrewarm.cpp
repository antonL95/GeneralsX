#include "W3DDevice/GameClient/W3DLayerBuffers.h"

#include "GameClient/Drawable.h"
#include "GameClient/DrawableInfo.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/CastleBehavior.h"
#include "GameLogic/Object.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DPropBuffer.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/scene.h"
#include "WW3D2/mesh.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/w3dfxmaterial.h"

#include "WW3D2/RenderDevice.h"

#include <cstdio>
#include <algorithm>
#include <limits>
#include <unordered_set>

static void Collect_Mesh_Models(RenderObjClass &object, std::unordered_set<MeshModelClass *> &seen,
	std::vector<MeshModelClass *> &models)
{
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		auto *model = static_cast<MeshClass &>(object).Peek_Model();
		if (model && seen.insert(model).second)
		{
			model->Add_Ref();
			models.push_back(model);
		}
	}
	for (int index = 0; index < object.Get_Num_Sub_Objects(); ++index)
	{
		if (auto *child = object.Get_Sub_Object(index))
		{
			Collect_Mesh_Models(*child, seen, models);
			child->Release_Ref();
		}
	}
}

void W3DLayerBuffers::Prewarm_Mesh(MeshModelClass &model)
{
	const bool wasLoad = LoadPrewarm;
	LoadPrewarm = true;
	const auto before = MeshPrewarmCounts;
	Prepare_Mesh(model);
	PreloadSums.meshes += MeshPrewarmCounts.models - before.models;
	PreloadSums.textures += MeshPrewarmCounts.textureUploads - before.textureUploads;
	PreloadSums.buffers += MeshPrewarmCounts.bufferUploads - before.bufferUploads;
	LoadPrewarm = wasLoad;
}

void W3DLayerBuffers::Bind_Texture_Twin(TextureClass &texture)
{
	if (!texture.Is_Initialized())
		TextureLoader::Request_Foreground_Loading(&texture);
	if (auto *source = texture.Peek_D3D_Base_Texture(); source && !texture.Is_Missing_Texture())
	{
		if (!Textures.Find(source))
		{
			Textures.Texture_Created(source);
			Textures.Texture_Named(source, texture.Get_Texture_Name().str());
		}
		Textures.Bind(source);
	}
}

void W3DLayerBuffers::Prewarm_Texture(TextureClass &texture)
{
	const bool wasLoad = LoadPrewarm;
	LoadPrewarm = true;
	const auto before = Textures.Counts();
	Bind_Texture_Twin(texture);
	PreloadSums.textures += Textures.Counts().uploads - before.uploads;
	LoadPrewarm = wasLoad;
}

void W3DLayerBuffers::Prewarm_Render_Object(RenderObjClass &object)
{
	std::unordered_set<MeshModelClass *> seen;
	std::vector<MeshModelClass *> models;
	Collect_Mesh_Models(object, seen, models);
	for (auto *model : models)
	{
		Prewarm_Mesh(*model);
		model->Release_Ref();
	}
}

void W3DLayerBuffers::Prewarm_Map_Meshes(SceneClass &scene, unsigned frame)
{
	struct LoadScope
	{
		bool &flag;
		bool saved;
		explicit LoadScope(bool &target) : flag(target), saved(target) { flag = true; }
		~LoadScope() { flag = saved; }
	} loadScope(LoadPrewarm);
	if (MapMeshBindings)
	{
		Prewarm_Unpacked_Map_Castles(scene, frame);
		return;
	}
	MapMeshBindings = true;
	FirstMapFrame = true;
	Frame = frame;
	MeshPrewarmCounts = {};
	Layer.Flush_Uploads();
	if (!SkipMeshPrewarm)
	{
		if (TheGameLogic)
			for (const auto *object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
				if (const auto *castle = CastleBehavior::find(object); castle && castle->hasPendingInitialUnpack())
					PendingMapCastles.push_back(object->getID());
		std::unordered_set<MeshModelClass *> seen;
		std::vector<MeshModelClass *> models;
		SceneIterator *objects = scene.Create_Iterator();
		for (objects->First(); !objects->Is_Done(); objects->Next())
			Collect_Mesh_Models(*objects->Current_Item(), seen, models);
		scene.Destroy_Iterator(objects);
		if (TheTerrainRenderObject)
			if (const auto *props = TheTerrainRenderObject->getPropBuffer())
				props->forEachRenderObject([&](RenderObjClass &object) {
					Collect_Mesh_Models(object, seen, models);
				});
		for (auto *model : models)
		{
			Mesh_Registered(*model);
			model->Release_Ref();
		}
	}
	MeshPrewarmCounts.uploadsSubmitted = Layer.Flush_Uploads();
	Print_Mesh_Prewarm("load", frame);
	MeshPrewarmCounts = {};
}

void W3DLayerBuffers::Prewarm_Unpacked_Map_Castles(SceneClass &scene, unsigned frame)
{
	if (PendingMapCastles.empty() || InFrame || !TheGameLogic)
		return;
	std::unordered_set<DrawableID> members;
	std::erase_if(PendingMapCastles, [&](ObjectID id) {
		const auto *object = TheGameLogic->findObjectByID(id);
		const auto *castle = object && !object->isDestroyed() ? CastleBehavior::find(object) : nullptr;
		if (!castle)
			return true;
		if (!castle->isUnpacked())
			return !castle->hasPendingInitialUnpack();
		for (const auto memberId : castle->getMemberIDs())
			if (const auto *member = TheGameLogic->findObjectByID(memberId))
				if (const auto *drawable = member->getDrawable())
					members.insert(drawable->getID());
		return true;
	});
	if (members.empty())
		return;
	std::unordered_set<MeshModelClass *> seen;
	std::vector<MeshModelClass *> models;
	SceneIterator *objects = scene.Create_Iterator();
	for (objects->First(); !objects->Is_Done(); objects->Next())
	{
		auto *object = objects->Current_Item();
		const auto *info = static_cast<const DrawableInfo *>(object->Get_User_Data());
		if (info && info->m_drawable && members.find(info->m_drawable->getID()) != members.end())
			Collect_Mesh_Models(*object, seen, models);
	}
	scene.Destroy_Iterator(objects);
	Frame = frame;
	Layer.Flush_Uploads();
	for (auto *model : models)
	{
		Mesh_Registered(*model);
		model->Release_Ref();
	}
	if (MeshPrewarmCounts.models)
	{
		MeshPrewarmCounts.uploadsSubmitted = Layer.Flush_Uploads();
		Print_Mesh_Prewarm("map-castle-unpack", frame);
		MeshPrewarmCounts = {};
	}
}

void W3DLayerBuffers::Reset_Map_Meshes()
{
	MapMeshBindings = false;
	PendingMapCastles.clear();
	FirstMapFrame = false;
	MeshPrewarmCounts = {};
	Mesh_Registrations_Invalidated();
}

void W3DLayerBuffers::Mesh_Registered(MeshModelClass &model)
{
	if (!MapMeshBindings || Find_Mesh(model))
		return;
	Prepare_Mesh(model);
	auto &twin = MeshTwins.at(&model);
	if (!twin.indices)
		return;
	const auto registration = DX8MeshRendererClass::Mesh_Registration(model);
	if (!registration)
		return;
	if (registration->indexCount != twin.indexCount || (twin.vertices && registration->fvf != twin.fvf))
	{
		++MeshPrewarmCounts.unavailable;
		Mesh_Unregistered(model);
		if (AuditMeshPrewarm)
			std::fprintf(stderr, "TEST layer-mesh-prewarm-miss frame=%u reason=registration-layout model=%s\n", Frame, model.Get_Name());
		return;
	}
	twin.registration = *registration;
	++MeshPrewarmCounts.attached;
}

void W3DLayerBuffers::Prepare_Mesh(MeshModelClass &model)
{
	auto [entry, inserted] = MeshTwins.try_emplace(&model);
	if (!inserted)
		return;
	++MeshPrewarmCounts.models;
	if (InFrame)
	{
		++MeshPrewarmCounts.late;
		if (AuditMeshPrewarm && !SkipMeshPrewarm)
			std::fprintf(stderr, "TEST layer-mesh-prewarm-late frame=%u source=registration model=%s\n", Frame, model.Get_Name());
	}
	if (!LoadPrewarm)
		Render::Note_Creation("buffer", model.Get_Name());
	const auto textureBefore = Textures.Counts();
	std::unordered_set<TextureClass *> seen;
	const auto bindTexture = [&](TextureClass *texture) {
		if (!texture || !seen.insert(texture).second)
			return;
		Bind_Texture_Twin(*texture);
	};
	for (int pass = 0; pass < model.Get_Pass_Count(); ++pass)
	{
		for (int stage = 0; stage < MeshMatDescClass::MAX_TEX_STAGES; ++stage)
		{
			if (model.Has_Texture_Array(pass, stage))
			{
				for (int polygon = 0; polygon < model.Get_Polygon_Count(); ++polygon)
					bindTexture(model.Peek_Texture(polygon, pass, stage));
			}
			else
				bindTexture(model.Peek_Single_Texture(pass, stage));
		}
	}
	if (const auto *fx = model.Peek_Fx_Materials())
	{
		for (unsigned material = 0; material < fx->materials.size(); ++material)
			bindTexture(model.Peek_Fx_Normal_Map(material));
	}
	const auto textureAfter = Textures.Counts();
	MeshPrewarmCounts.textureUploads += textureAfter.uploads - textureBefore.uploads;
	MeshPrewarmCounts.textureBytes += textureAfter.uploadedBytes - textureBefore.uploadedBytes;

	W3DMeshGeometry geometry;
	if (!DX8MeshRendererClass::Pack_Mesh_Geometry(model, geometry))
	{
		++MeshPrewarmCounts.unavailable;
		if (AuditMeshPrewarm)
			std::fprintf(stderr, "TEST layer-mesh-prewarm-miss frame=%u reason=cpu-geometry model=%s\n", Frame, model.Get_Name());
		return;
	}
	const auto upload = [&](Render::BufferUsage usage, const void *data, std::size_t bytes, const char *label) {
		if (bytes == 0 || bytes > std::numeric_limits<std::uint32_t>::max())
			return Render::BufferId{};
		const Render::BufferDesc desc{usage, static_cast<std::uint32_t>(bytes), data, label};
		const auto id = Layer.Create_Buffer(desc);
		if (id)
		{
			++MeshPrewarmCounts.bufferUploads;
			MeshPrewarmCounts.bufferBytes += bytes;
		}
		return id;
	};
	auto &twin = entry->second;
	twin.indices = upload(Render::BufferUsage::Index, geometry.indices.data(),
		geometry.indices.size() * sizeof(geometry.indices[0]), "mesh-local indices");
	if (twin.indices && !geometry.vertices.empty())
		twin.vertices = upload(Render::BufferUsage::Vertex, geometry.vertices.data(), geometry.vertices.size(), "mesh-local vertices");
	if (!twin.indices || (!geometry.vertices.empty() && !twin.vertices))
	{
		++MeshPrewarmCounts.unavailable;
		if (twin.indices)
			Layer.Release_Buffer(twin.indices);
		twin = {};
		if (AuditMeshPrewarm)
			std::fprintf(stderr, "TEST layer-mesh-prewarm-miss frame=%u reason=buffer-allocation model=%s\n", Frame, model.Get_Name());
		return;
	}
	twin.fvf = geometry.fvf;
	twin.indexCount = static_cast<unsigned>(geometry.indices.size());
	twin.indexData = std::move(geometry.indices);
}

const W3DLayerMeshTwin *W3DLayerBuffers::Find_Mesh(const MeshModelClass &model) const
{
	const auto found = MeshTwins.find(&model);
	return found != MeshTwins.end() && found->second.registration.indexCount ? &found->second : nullptr;
}

void W3DLayerBuffers::Mesh_Unregistered(const MeshModelClass &model)
{
	const auto found = MeshTwins.find(&model);
	if (found == MeshTwins.end())
		return;
	if (found->second.vertices)
		Layer.Release_Buffer(found->second.vertices);
	if (found->second.indices)
		Layer.Release_Buffer(found->second.indices);
	MeshTwins.erase(found);
}

void W3DLayerBuffers::Mesh_Registrations_Invalidated()
{
	for (const auto &[model, twin] : MeshTwins)
	{
		if (twin.vertices)
			Layer.Release_Buffer(twin.vertices);
		if (twin.indices)
			Layer.Release_Buffer(twin.indices);
	}
	MeshTwins.clear();
}

void W3DLayerBuffers::Print_Mesh_Prewarm(const char *phase, unsigned frame) const
{
	if (!AuditMeshPrewarm)
		return;
	std::fprintf(stderr, "TEST layer-mesh-prewarm phase=%s frame=%u enabled=%d models=%u attached=%u late=%u unavailable=%u "
		"buffer_uploads=%u buffer_bytes=%llu texture_uploads=%llu texture_bytes=%llu submitted=%llu\n", phase, frame, !SkipMeshPrewarm,
		MeshPrewarmCounts.models, MeshPrewarmCounts.attached, MeshPrewarmCounts.late,
		MeshPrewarmCounts.unavailable, MeshPrewarmCounts.bufferUploads,
		static_cast<unsigned long long>(MeshPrewarmCounts.bufferBytes),
		static_cast<unsigned long long>(MeshPrewarmCounts.textureUploads),
		static_cast<unsigned long long>(MeshPrewarmCounts.textureBytes),
		static_cast<unsigned long long>(MeshPrewarmCounts.uploadsSubmitted));
}
