#!/usr/bin/env sh

# Set local scope for the variables with windows NT shell
if [ -n "$OS" ] && [ "$OS" = "Windows_NT" ]; then
  # Set variables for Windows NT shell
  BASENAME="$(basename "$0")"
  DIRNAME="$(dirname "$0")"
  if [ "$DIRNAME" = "." ]; then
    DIRNAME="$(pwd)"
  fi
  GRADLEW_HOME="$DIRNAME"
  CLASSPATH="$GRADLEW_HOME\gradle\wrapper\gradle-wrapper.jar"
  # Add default JVM options here. You can also use JAVA_OPTS and GRADLE_OPTS to pass JVM options to this script.
  DEFAULT_JVM_OPTS="-Xmx3G -Dfile.encoding=UTF-8"
  # Find java.exe
  if [ -n "$JAVA_HOME" ]; then
    if [ -x "$JAVA_HOME\bin\java.exe" ]; then
      JAVACMD="$JAVA_HOME\bin\java.exe"
    else
      JAVACMD="java.exe"
    fi
  else
    JAVACMD="java.exe"
  fi
  # Run Gradle
  "$JAVACMD" $DEFAULT_JVM_OPTS -cp "$CLASSPATH" org.gradle.wrapper.GradleWrapperMain "$@"
  exit $?
else
  # Set variables for Unix shell
  BASENAME="$(basename "$0")"
  DIRNAME="$(dirname "$0")"
  if [ "$DIRNAME" = "." ]; then
    DIRNAME="$(pwd)"
  fi
  GRADLEW_HOME="$DIRNAME"
  CLASSPATH="$GRADLEW_HOME/gradle/wrapper/gradle-wrapper.jar"
  # Add default JVM options here. You can also use JAVA_OPTS and GRADLE_OPTS to pass JVM options to this script.
  DEFAULT_JVM_OPTS="-Xmx3G -Dfile.encoding=UTF-8"
  # Find java
  if [ -n "$JAVA_HOME" ]; then
    if [ -x "$JAVA_HOME/bin/java" ]; then
      JAVACMD="$JAVA_HOME/bin/java"
    else
      JAVACMD="java"
    fi
  else
    JAVACMD="java"
  fi
  # Run Gradle
  "$JAVACMD" $DEFAULT_JVM_OPTS -cp "$CLASSPATH" org.gradle.wrapper.GradleWrapperMain "$@"
  exit $?
fi
