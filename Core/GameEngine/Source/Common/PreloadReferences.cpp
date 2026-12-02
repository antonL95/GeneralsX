#include "PreRTS.h"

#include "Common/PreloadReferences.h"

#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/ObjectCreationList.h"

#include <iterator>
#include <unordered_map>

namespace
{
typedef std::unordered_map<const void*, std::vector<PreloadReferences::Entry> > ReferenceMap;

ReferenceMap& references()
{
	static ReferenceMap map;
	return map;
}
}

namespace PreloadReferences
{
void add( const void* owner, Kind kind, const char* name, Bool mapScoped )
{
	if( owner == nullptr || name == nullptr || *name == '\0' )
		return;
	std::vector<Entry>& entries = references()[owner];
	for( std::vector<Entry>::const_iterator it = entries.begin(); it != entries.end(); ++it )
		if( it->kind == kind && it->name.compareNoCase( name ) == 0 )
			return;
	Entry entry;
	entry.kind = kind;
	entry.name = name;
	entry.mapScoped = mapScoped;
	entries.push_back( entry );
}

void dropMapScoped()
{
	ReferenceMap& map = references();
	for( ReferenceMap::iterator it = map.begin(); it != map.end(); )
	{
		std::vector<Entry>& entries = it->second;
		for( std::vector<Entry>::iterator entry = entries.begin(); entry != entries.end(); )
			entry = entry->mapScoped ? entries.erase( entry ) : entry + 1;
		it = entries.empty() ? map.erase( it ) : std::next( it );
	}
}

const std::vector<Entry>* find( const void* owner )
{
	ReferenceMap& map = references();
	ReferenceMap::const_iterator it = map.find( owner );
	return it == map.end() ? nullptr : &it->second;
}

void forward( const void* owner, PreloadSink& sink )
{
	const std::vector<Entry>* entries = find( owner );
	if( entries == nullptr )
		return;
	for( std::vector<Entry>::const_iterator it = entries->begin(); it != entries->end(); ++it )
	{
		switch( it->kind )
		{
			case OBJECT_CREATION_LIST:
				if( TheObjectCreationListStore != nullptr )
					sink.addObjectCreationList( TheObjectCreationListStore->findObjectCreationList( it->name.str() ) );
				break;
			case FX_LIST:
				if( TheFXListStore != nullptr )
					sink.addFXList( TheFXListStore->findFXList( it->name.str() ) );
				break;
			case PARTICLE_SYSTEM:
				if( TheParticleSystemManager != nullptr )
					sink.addParticleSystem( TheParticleSystemManager->findTemplate( it->name ) );
				break;
		}
	}
}
}
