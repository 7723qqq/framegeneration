/**
 * @name Vulkan resource leak — VkDeviceMemory not freed
 * @description Detects VkDeviceMemory allocations that are never freed with vkFreeMemory.
 *              Vulkan resources must be explicitly freed — the driver does not garbage collect.
 * @kind path-problem
 * @problem.severity error
 * @security-severity 8.0
 * @precision high
 * @id cpp/vulkan-device-memory-leak
 * @tags security
 *       external/cwe/cwe-401
 *       external/cwe/cwe-775
 */

import cpp
import semmle.code.cpp.dataflow.TaintTracking
import semmle.code.cpp.controlflow.Guards

from FunctionCall alloc, FunctionCall free
where
  alloc.getTarget().getName() = "vkAllocateMemory" and
  not exists(FunctionCall free |
    free.getTarget().getName() = "vkFreeMemory" and
    free.getArgument(1).getType() = alloc.getArgument(2).getType()
  )
select alloc, "VkDeviceMemory allocated here is never freed with vkFreeMemory"