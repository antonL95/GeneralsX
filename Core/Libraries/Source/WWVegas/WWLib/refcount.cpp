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

/***********************************************************************************************
 ***              C O N F I D E N T I A L  ---  W E S T W O O D  S T U D I O S               ***
 ***********************************************************************************************
 *                                                                                             *
 *                 Project Name : Westwood Library                                             *
 *                                                                                             *
 *                     $Archive:: /Commando/Code/wwlib/refcount.cpp                           $*
 *                                                                                             *
 *                      $Author:: Greg_h                                                      $*
 *                                                                                             *
 *                     $Modtime:: 8/28/01 9:24a                                               $*
 *                                                                                             *
 *                    $Revision:: 17                                                          $*
 *                                                                                             *
 *---------------------------------------------------------------------------------------------*
 * Functions:                                                                                  *
 *   RefCountClass::Add_Active_Ref -- add a new referenced object to the list                   *
 *   RefCountClass::Set_Ref_Owner -- update the owner file/line for the given object            *
 *   RefCountClass::Remove_Active_Ref -- remove an object from the active refs list             *
 *   RefCountClass::Validate_Active_Ref -- Confirm a pointer has a node in the active ref list  *
 * - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - - */


#include "refcount.h"

#include <Utility/intrin_compat.h>
#include <mutex>
#include <vector>

namespace
{

std::atomic<bool> s_hasDeferredDeleteThread{false};
std::mutex s_deferredDeleteMutex;
std::thread::id s_deferredDeleteThread{};
std::vector<RefCountClass*> s_deferredDeletes;

}

void RefCountClass::Set_Deferred_Delete_Thread(std::thread::id id)
{
	std::lock_guard<std::mutex> lock(s_deferredDeleteMutex);
	s_deferredDeleteThread = id;
	s_hasDeferredDeleteThread.store(true, std::memory_order_release);
}

void RefCountClass::Clear_Deferred_Delete_Thread()
{
	std::lock_guard<std::mutex> lock(s_deferredDeleteMutex);
	s_hasDeferredDeleteThread.store(false, std::memory_order_release);
	s_deferredDeleteThread = std::thread::id{};
}

size_t RefCountClass::Drain_Deferred_Deletes()
{
	std::vector<RefCountClass*> toDelete;
	{
		std::lock_guard<std::mutex> lock(s_deferredDeleteMutex);
		if (s_deferredDeletes.empty())
			return 0;
		toDelete.swap(s_deferredDeletes);
	}
	for (RefCountClass* obj : toDelete)
		obj->Delete_This();
	return toDelete.size();
}

void RefCountClass::Delete_Or_Defer(RefCountClass* obj)
{
	if (s_hasDeferredDeleteThread.load(std::memory_order_acquire))
	{
		std::lock_guard<std::mutex> lock(s_deferredDeleteMutex);
		if (s_hasDeferredDeleteThread.load(std::memory_order_relaxed) &&
			std::this_thread::get_id() == s_deferredDeleteThread)
		{
			s_deferredDeletes.push_back(obj);
			return;
		}
	}
	obj->Delete_This();
}

#ifdef RTS_DEBUG

static std::mutex s_activeRefMutex;
std::atomic<int> RefCountClass::TotalRefs{0};
RefCountListClass RefCountClass::ActiveRefList;



/***********************************************************************************************
 * RefCountClass::Add_Active_Ref -- add a new referenced object to the list                     *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   3/16/98    GTH : Created.                                                                 *
 *=============================================================================================*/
RefCountClass *	RefCountClass::Add_Active_Ref(RefCountClass *obj)
{
	std::lock_guard<std::mutex> lock(s_activeRefMutex);
	ActiveRefList.Add_Head(&(obj->ActiveRefNode));
	obj->ActiveRefInfo.File = nullptr;
	obj->ActiveRefInfo.Line = 0;
	return obj;
}

/***********************************************************************************************
 * RefCountClass::Set_Ref_Owner -- update the owner file/line for the given object              *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   3/16/98    GTH : Created.                                                                 *
 *=============================================================================================*/
RefCountClass *	RefCountClass::Set_Ref_Owner(RefCountClass *obj,const char * file,int line)
{
//	static RefCountClass *hunt = (RefCountClass *)0x06558890;
	static RefCountClass *hunt = (RefCountClass *)0x0;
	if (obj == hunt) {
		assert(0);
	}
	obj->ActiveRefInfo.File = file;
	obj->ActiveRefInfo.Line = line;
	return obj;
}


/***********************************************************************************************
 * RefCountClass::Remove_Active_Ref -- remove an object from the active refs list               *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   3/16/98    GTH : Created.                                                                 *
 *=============================================================================================*/
void RefCountClass::Remove_Active_Ref(RefCountClass * obj)
{
	std::lock_guard<std::mutex> lock(s_activeRefMutex);
#ifdef PARANOID_REFCOUNTS
	assert(Validate_Active_Ref(obj));
#endif
	obj->ActiveRefNode.Unlink();
}

/***********************************************************************************************
 * RefCountClass::Validate_Active_Ref -- Confirm a pointer has a node in the active ref list    *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   2/06/99    EHC: Created.                                                                 *
 *=============================================================================================*/
bool RefCountClass::Validate_Active_Ref(RefCountClass * obj)
{
	RefCountNodeClass *node = ActiveRefList.First();
	while (node) {
		if (node->Get() == obj) return true;
		node = node->Next();
	}
	return false;
}

/***********************************************************************************************
 * RefCountClass::Inc_Total_Refs -- increments the total reference count                        *
 *                                                                                             *
 * INPUT:                                                                                      *
 *                                                                                             *
 * OUTPUT:                                                                                     *
 *                                                                                             *
 * WARNINGS:                                                                                   *
 *                                                                                             *
 * HISTORY:                                                                                    *
 *   2/06/99    EHC: Created.                                                                 *
 *=============================================================================================*/
void RefCountClass::Inc_Total_Refs(const RefCountClass * obj)
{
#ifdef PARANOID_REFCOUNTS
	assert(Validate_Active_Ref(obj));
#else
	(void)obj;
#endif
	TotalRefs.fetch_add(1, std::memory_order_relaxed);
}

RefCountClass* BreakOnReference = 0;

void RefCountClass::Add_Ref() const
{
	NumRefs.fetch_add(1, std::memory_order_relaxed);

	if (this == BreakOnReference) {
		__debugbreak();
	}
	Inc_Total_Refs(this);
}

void RefCountClass::Dec_Total_Refs(const RefCountClass * obj)
{
#ifdef PARANOID_REFCOUNTS
	assert(Validate_Active_Ref(obj));
#endif
	TotalRefs.fetch_sub(1, std::memory_order_relaxed);

	if (obj == BreakOnReference) {
		__debugbreak();
	}
}

#endif // RTS_DEBUG
