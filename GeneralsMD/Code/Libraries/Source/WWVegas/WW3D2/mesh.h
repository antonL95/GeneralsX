/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/* $Header: /Commando/Code/ww3d2/mesh.h 16    11/07/01 5:50p Jani_p $ */
/***********************************************************************************************
 ***                            Confidential - Westwood Studios                              ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Commando / G 3D engine                                       *
 *                                                                                             *
 *                    File Name : MESH.h                                                       *
 *                                                                                             *
 *                   Programmer : Greg Hjelstrom                                               *
 *                                                                                             *
 *                   Start Date : 06/11/97                                                     *
 *                                                                                             *
 *                  Last Update : June 11, 1997 [GH]                                           *
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */

#pragma once

#include "WWLib/always.h"
#include "WW3D2/rendobj.h"
#include "WWLib/bittype.h"
#include "WW3D2/w3derr.h"
#include "lightenvironment.h"

#include <memory>
#include <span>

struct RenderMeshMember
{
	LightEnvironmentClass lighting;
	const LightEnvironmentClass *source;
};

class MeshBuilderClass;
class HModelClass;
class AuxMeshDataClass;
class MeshLoadInfoClass;
class W3DMeshClass;
class MaterialInfoClass;
class ChunkLoadClass;
class ChunkSaveClass;
class RenderInfoClass;
class MeshModelClass;
class DecalMeshClass;
class MaterialPassClass;
class IndexBufferClass;
struct W3dMeshHeaderStruct;
struct W3dTexCoordStruct;
class TextureClass;
class VertexMaterialClass;
struct VertexFormatXYZNDUV2;

/**
** MeshClass -- Render3DObject for rendering meshes.
*/
struct MeshPoseCache;

struct MeshSkinWork
{
	unsigned long long calls = 0;
	unsigned long long vertices = 0;
	unsigned long long deforms = 0;
	unsigned long long microseconds = 0;
};

struct MeshSkinRoute
{
	unsigned long long instances = 0;
	unsigned long long uniqueBytes = 0;
	unsigned long long draws = 0;
	unsigned long long drawBytes = 0;
	unsigned long long deformed = 0;
	unsigned long long cached = 0;
};

enum MeshSkinRouteKind : unsigned
{
	MESH_SKIN_ROUTE_DX8 = 0,
	MESH_SKIN_ROUTE_EFFECT = 1,
	MESH_SKIN_ROUTE_COUNT = 2
};

class MeshClass : public RenderObjClass
{
	W3DMPO_CODE(MeshClass)
public:

	MeshClass();
	MeshClass(const MeshClass & src);
	MeshClass & operator = (const MeshClass &);
	virtual ~MeshClass() override;

	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface
	/////////////////////////////////////////////////////////////////////////////
	virtual RenderObjClass *	Clone() const override;
	virtual int						Class_ID() const override { return CLASSID_MESH; }
	virtual const char *			Get_Name() const override;
	virtual void					Set_Name(const char * name) override;
	virtual int						Get_Num_Polys() const override;
	virtual void					Render(RenderInfoClass & rinfo) override;
	bool								Render_Material_Pass(MaterialPassClass * pass,IndexBufferClass * ib,bool instanced = false);
	virtual void					Special_Render(SpecialRenderInfoClass & rinfo) override;

	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - Collision Detection
	/////////////////////////////////////////////////////////////////////////////
	virtual bool					Cast_Ray(RayCollisionTestClass & raytest) override;
	virtual bool					Cast_AABox(AABoxCollisionTestClass & boxtest) override;
	virtual bool					Cast_OBBox(OBBoxCollisionTestClass & boxtest) override;
	virtual bool					Intersect_AABox(AABoxIntersectionTestClass & boxtest) override;
	virtual bool					Intersect_OBBox(OBBoxIntersectionTestClass & boxtest) override;

	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - Bounding Volumes
	/////////////////////////////////////////////////////////////////////////////
	virtual void					Get_Obj_Space_Bounding_Sphere(SphereClass & sphere) const override;
   virtual void					Get_Obj_Space_Bounding_Box(AABoxClass & box) const override;

	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - Attributes, Options, Properties, etc
	/////////////////////////////////////////////////////////////////////////////
	virtual void					Scale(float scale) override;
	virtual void					Scale(float scalex, float scaley, float scalez) override;
	virtual MaterialInfoClass * Get_Material_Info() override;

   virtual int						Get_Sort_Level() const override;
   virtual void					Set_Sort_Level(int level) override;


	/////////////////////////////////////////////////////////////////////////////
	// Render Object Interface - Decals
	/////////////////////////////////////////////////////////////////////////////
	virtual void					Create_Decal(DecalGeneratorClass * generator) override;
	virtual void					Delete_Decal(uint32 decal_id) override;

	/////////////////////////////////////////////////////////////////////////////
	// MeshClass Interface
	/////////////////////////////////////////////////////////////////////////////
	WW3DErrorType					Init(const MeshBuilderClass & builder,MaterialInfoClass * matinfo,const char * name,const char * hmodelname);
	WW3DErrorType					Load_W3D(ChunkLoadClass & cload);
	void								Generate_Culling_Tree();
	MeshModelClass *				Get_Model();
	MeshModelClass *				Peek_Model();
	uint32							Get_W3D_Flags();
	const char *					Get_User_Text() const;
	int								Get_Draw_Call_Count() const;

	bool								Contains(const Vector3 &point);

	void								Get_Deformed_Vertices(Vector3 *dst_vert, Vector3 *dst_norm);
	void								Get_Deformed_Vertices(Vector3 *dst_vert);
	std::span<const Vector3>			Peek_Deformed_Positions();
	struct DeformedPose
	{
		std::span<const Vector3> positions;
		std::span<const Vector3> normals;
	};
	DeformedPose							Peek_Deformed_Pose();
	bool									Prepare_Pose(bool need_normals);
	static bool							Counting_Skin_Work();
	static void						Count_Skin_Work(bool enabled);
	static MeshSkinWork				Take_Skin_Work();
	static void						Note_Skin_Draw(MeshSkinRouteKind route, const MeshClass *mesh, size_t vertexBytes);
	static void						Take_Skin_Routes(MeshSkinRoute (&routes)[MESH_SKIN_ROUTE_COUNT]);

	void Set_Lighting_Environment(LightEnvironmentClass *light);
	LightEnvironmentClass *Get_Lighting_Environment() { return LightEnvironment; }
	const std::shared_ptr<RenderMeshMember> &Get_Render_Member() const { return RenderMember; }

	float	Get_Alpha_Override() { return m_alphaOverride;}

	void								Set_Next_Visible_Skin(MeshClass * next_visible) { NextVisibleSkin = next_visible; }
	MeshClass *						Peek_Next_Visible_Skin() { return NextVisibleSkin; }

	void								Set_Base_Vertex_Offset(int base) { BaseVertexOffset = base; }
	int								Get_Base_Vertex_Offset() { return BaseVertexOffset; }

	void								Set_Needs_Skin_Vertices(bool needed) { NeedsSkinVertices = needed; }
	bool								Needs_Skin_Vertices() const { return NeedsSkinVertices; }
	void								Set_Used_Skin_Vertices(bool used) { UsedSkinVertices = used; }
	bool								Used_Skin_Vertices() const { return UsedSkinVertices; }
	bool								Has_Skin_Overlay() const { return HasSkinMaterialPass || DecalMesh; }
	bool								Has_Skin_Decal() const { return DecalMesh != nullptr; }

	// Do old .w3d mesh files get fog turned on or off?
	static bool						Legacy_Meshes_Fogged;

	void								Replace_Texture(TextureClass* texture,TextureClass* new_texture);
	void								Replace_VertexMaterial(VertexMaterialClass* vmat,VertexMaterialClass* new_vmat);

	void								Make_Unique(bool force_meshmdl_clone = false);
	unsigned							Get_Debug_Id() const { return  MeshDebugId; }

	void								Set_Debugger_Disable(bool b) { IsDisabledByDebugger=b; }
	bool								Is_Disabled_By_Debugger() const { return IsDisabledByDebugger; }

protected:

	virtual void					Add_Dependencies_To_List (DynamicVectorClass<StringClass> &file_list, bool textures_only = false) override;

	virtual void					Update_Cached_Bounding_Volumes() const override;

	void								Free();

	void								install_materials(MeshLoadInfoClass * loadinfo);
	void								clone_materials(const MeshClass & srcmesh);

	MeshModelClass *				Model;
	DecalMeshClass *				DecalMesh;
	bool							HasSkinMaterialPass = false;

	void Set_Render_Member(const RenderInfoClass &info);
	LightEnvironmentClass *		LightEnvironment;		// cached pointer to the light environment for this mesh
	std::shared_ptr<RenderMeshMember> RenderMember;
	LightEnvironmentClass     m_localLightEnv;	//added for 'Generals'
	float					m_alphaOverride;	//added for 'Generals' to allow variable alpha on meshes.
	float					m_materialPassEmissiveOverride;	//added for 'Generals' to allow variable emissive on additional passes.
	float					m_materialPassAlphaOverride;	//added for 'Generals' to allow variable alpha on additional render passes.
	int								BaseVertexOffset;		// offset to our first vertex in whatever vb this mesh is in.
	MeshClass *						NextVisibleSkin;		// linked list of visible skins

	unsigned							MeshDebugId;
	bool								IsDisabledByDebugger;

	const MeshPoseCache &			Update_Pose_Cache(bool need_normals);
	bool									Deform_Pose(bool need_normals);

	std::unique_ptr<MeshPoseCache>	PoseCache;
	bool								NeedsSkinVertices = true;
	bool								UsedSkinVertices = false;

	friend class MeshBuilderClass;
};

inline MeshModelClass * MeshClass::Peek_Model()
{
	return Model;
}


// This utility function recurses throughout the subobjects of a renderobject,
// and for each MeshClass it finds it sets the given MeshModel flag on its
// model. This is useful for stuff like making a RenderObjects' polys sort.
//void Set_MeshModel_Flag(RenderObjClass *robj, MeshModelClass::FlagsType flag, int onoff);
void Set_MeshModel_Flag(RenderObjClass *robj, int flag, int onoff);
