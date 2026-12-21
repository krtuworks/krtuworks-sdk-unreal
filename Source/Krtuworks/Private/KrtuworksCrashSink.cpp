#include "KrtuworksCrashSink.h"

void FKrtuworksCrashSink::Send(krtu::CrashInput Input)
{
	if (!bStopping.load() && Report)
	{
		Report(std::move(Input));
	}
}
