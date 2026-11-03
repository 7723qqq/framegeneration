#pragma once
#ifndef DXBCCHECKSUM_H
#define DXBCCHECKSUM_H

BOOL CalculateDXBCChecksum(BYTE* pData, DWORD dwSize, DWORD dwHash[4]);

#endif