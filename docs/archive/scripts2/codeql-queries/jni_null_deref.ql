/**
 * @name JNI null pointer dereference after GetObjectClass/FindClass
 * @description Detects JNI calls that use the result of GetObjectClass/FindClass
 *              without null-checking, which can crash the JVM if the class is not found.
 * @kind problem
 * @problem.severity error
 * @precision high
 * @id cpp/jni-null-deref-after-class-lookup
 * @tags security
 *       external/cwe/cwe-476
 */

import cpp

from FunctionCall classLookup, VariableAccess use
where
  (classLookup.getTarget().getName() = "GetObjectClass" or
   classLookup.getTarget().getName() = "FindClass") and
  use.getVariable() = classLookup.getASimpleDefinition() and
  not exists(GuardCondition guard |
    guard.controls(use.getBasicBlock()) and
    guard.getAChild*().(RelationalOperation).getAnOperand() = use
  )
select use, "JNI class reference used without null check after $@",
  classLookup, "class lookup here"