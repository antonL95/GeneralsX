#pragma once

#include "Common/AsciiString.h"

#include <vector>

class ThingTemplate;
class WeaponTemplate;
class ObjectCreationList;
class FXList;
class ParticleSystemTemplate;

class PreloadSink
{
public:
	virtual ~PreloadSink() = default;
	virtual void addTemplate( const ThingTemplate* thingTemplate ) = 0;
	virtual void addWeapon( const WeaponTemplate* weapon ) = 0;
	virtual void addObjectCreationList( const ObjectCreationList* list ) = 0;
	virtual void addFXList( const FXList* list ) = 0;
	virtual void addParticleSystem( const ParticleSystemTemplate* system ) = 0;
};

namespace PreloadReferences
{
enum Kind
{
	OBJECT_CREATION_LIST,
	FX_LIST,
	PARTICLE_SYSTEM
};

struct Entry
{
	Kind kind;
	AsciiString name;
	Bool mapScoped;
};

void add( const void* owner, Kind kind, const char* name, Bool mapScoped );
void dropMapScoped();
const std::vector<Entry>* find( const void* owner );
void forward( const void* owner, PreloadSink& sink );
}
