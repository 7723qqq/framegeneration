package com.framegeneration.fsr3;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * @brief FSR3Logger component for framegeneration
 * @details Provides functionality for the FSR3Logger module.
 */
public class FSR3Logger {

    private static final Logger LOGGER = LoggerFactory.getLogger("framegeneration/FSR3");
    private static final String TAG = "[FSR3]";

    private static String formatMessage(String message, Object... args) {
        if (args == null || args.length == 0) {
            return message;
        }
        StringBuilder sb = new StringBuilder(message.length() + 32);
        int argIndex = 0;
        int i = 0;
        while (i < message.length()) {
            if (i + 1 < message.length() && message.charAt(i) == '{' && message.charAt(i + 1) == '}') {
                sb.append(argIndex < args.length ? String.valueOf(args[argIndex++]) : "{}");
                i += 2;
            } else {
                sb.append(message.charAt(i));
                i++;
            }
        }
        return sb.toString();
    }

    public static void info(String message) {
        LOGGER.info(TAG + " " + message);
    }

    public static void info(String format, Object arg) {
        LOGGER.info(TAG + " " + formatMessage(format, arg));
    }

    public static void info(String format, Object arg1, Object arg2) {
        LOGGER.info(TAG + " " + formatMessage(format, arg1, arg2));
    }

    public static void info(String format, Object arg1, Object arg2, Object arg3) {
        LOGGER.info(TAG + " " + formatMessage(format, arg1, arg2, arg3));
    }

    public static void info(String format, Object arg1, Object arg2, Object arg3, Object arg4) {
        LOGGER.info(TAG + " " + formatMessage(format, arg1, arg2, arg3, arg4));
    }

    public static void warn(String message) {
        LOGGER.warn(TAG + " " + message);
    }

    public static void warn(String format, Object arg) {
        LOGGER.warn(TAG + " " + formatMessage(format, arg));
    }

    public static void warn(String format, Object arg1, Object arg2) {
        LOGGER.warn(TAG + " " + formatMessage(format, arg1, arg2));
    }

    public static void warn(String format, Object arg1, Object arg2, Object arg3) {
        LOGGER.warn(TAG + " " + formatMessage(format, arg1, arg2, arg3));
    }

    public static void warn(String format, Object arg1, Object arg2, Object arg3, Object arg4) {
        LOGGER.warn(TAG + " " + formatMessage(format, arg1, arg2, arg3, arg4));
    }

    public static void error(String message) {
        LOGGER.error(TAG + " " + message);
    }

    public static void error(String format, Object arg) {
        LOGGER.error(TAG + " " + formatMessage(format, arg));
    }

    public static void error(String format, Object arg1, Object arg2) {
        LOGGER.error(TAG + " " + formatMessage(format, arg1, arg2));
    }

    public static void error(String format, Object arg1, Object arg2, Object arg3) {
        LOGGER.error(TAG + " " + formatMessage(format, arg1, arg2, arg3));
    }

    public static void error(String format, Object arg1, Object arg2, Object arg3, Object arg4) {
        LOGGER.error(TAG + " " + formatMessage(format, arg1, arg2, arg3, arg4));
    }

    public static void error(String message, Throwable t) {
        LOGGER.error(TAG + " " + message, t);
    }

    public static void debug(String message) {
        if (isDebugEnabled()) {
            LOGGER.debug(TAG + " " + message);
        }
    }

    public static void debug(String format, Object arg) {
        if (isDebugEnabled()) {
            LOGGER.debug(TAG + " " + formatMessage(format, arg));
        }
    }

    public static void debug(String format, Object arg1, Object arg2) {
        if (isDebugEnabled()) {
            LOGGER.debug(TAG + " " + formatMessage(format, arg1, arg2));
        }
    }

    public static void debug(String format, Object arg1, Object arg2, Object arg3) {
        if (isDebugEnabled()) {
            LOGGER.debug(TAG + " " + formatMessage(format, arg1, arg2, arg3));
        }
    }

    public static void debug(String format, Object arg1, Object arg2, Object arg3, Object arg4) {
        if (isDebugEnabled()) {
            LOGGER.debug(TAG + " " + formatMessage(format, arg1, arg2, arg3, arg4));
        }
    }

    public static void info(String format, Object... args) {
        LOGGER.info(TAG + " " + formatMessage(format, args));
    }

    public static void warn(String format, Object... args) {
        LOGGER.warn(TAG + " " + formatMessage(format, args));
    }

    public static void error(String format, Object... args) {
        LOGGER.error(TAG + " " + formatMessage(format, args));
    }

    public static void debug(String format, Object... args) {
        if (isDebugEnabled()) {
            LOGGER.debug(TAG + " " + formatMessage(format, args));
        }
    }

    public static boolean isDebugEnabled() {
        return System.getProperty("fsr3.debug", "false").equalsIgnoreCase("true");
    }
}
