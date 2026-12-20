#pragma once

#include "CoreMinimal.h"
#include "Serialization/Archive.h"

namespace AASim
{
	/**
	 * While loading: can Count entries of at least MinBytesEach bytes each still follow in this
	 * archive? Asked before making room for a list whose length was read from a save, so that a
	 * damaged length cannot ask for gigabytes of memory. True when the archive cannot tell its size.
	 */
	inline bool CountFitsInArchive(FArchive& Ar, int64 Count, int64 MinBytesEach)
	{
		if (Count < 0)
		{
			return false;
		}
		const int64 Total = Ar.TotalSize();
		if (Total < 0)
		{
			return true;
		}
		return Count <= (Total - Ar.Tell()) / FMath::Max<int64>(MinBytesEach, 1);
	}
}
