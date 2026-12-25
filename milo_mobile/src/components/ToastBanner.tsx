import React from 'react';
import { Platform, StyleSheet, Text, TouchableOpacity, View } from 'react-native';
import { useSafeAreaInsets } from 'react-native-safe-area-context';
import { AlertCircleIcon, CloseIcon } from './Icons';

export interface ToastMessage {
  id: number;
  text: string;
  type: 'error' | 'info' | 'success';
}

interface ToastBannerProps {
  toast: ToastMessage | null;
  onDismiss: () => void;
}

export const ToastBanner: React.FC<ToastBannerProps> = ({ toast, onDismiss }) => {
  const insets = useSafeAreaInsets();

  if (!toast) return null;

  const isError = toast.type === 'error';
  const isSuccess = toast.type === 'success';

  const bannerStyle = isError
    ? styles.errorBanner
    : isSuccess
      ? styles.successBanner
      : styles.infoBanner;

  const textStyle = isError
    ? styles.errorText
    : isSuccess
      ? styles.successText
      : styles.infoText;

  const iconColor = isError ? '#B91C1C' : isSuccess ? '#15803D' : '#0369A1';
  const topOffset = Math.max(insets.top, Platform.OS === 'android' ? 24 : 12) + 8;

  return (
    <View
      pointerEvents="box-none"
      style={[
        styles.wrapper,
        {
          top: topOffset,
          left: Math.max(insets.left, 16),
          right: Math.max(insets.right, 16),
        },
      ]}
    >
      <View style={[styles.banner, bannerStyle]}>
        <AlertCircleIcon size={18} color={iconColor} />
        <Text style={[styles.text, textStyle]}>{toast.text}</Text>
        <TouchableOpacity
          onPress={onDismiss}
          hitSlop={{ top: 10, bottom: 10, left: 10, right: 10 }}
          accessibilityLabel="Dismiss message"
        >
          <CloseIcon size={18} color={iconColor} />
        </TouchableOpacity>
      </View>
    </View>
  );
};

const styles = StyleSheet.create({
  wrapper: {
    position: 'absolute',
    zIndex: 9999,
    elevation: 10,
  },
  banner: {
    flexDirection: 'row',
    alignItems: 'center',
    gap: 8,
    paddingHorizontal: 14,
    paddingVertical: 12,
    borderRadius: 12,
    borderWidth: 1,
    shadowColor: '#0F172A',
    shadowOpacity: 0.12,
    shadowRadius: 8,
    shadowOffset: { width: 0, height: 3 },
  },
  errorBanner: {
    backgroundColor: '#FEF2F2',
    borderColor: '#FECACA',
  },
  successBanner: {
    backgroundColor: '#F0FDF4',
    borderColor: '#BBF7D0',
  },
  infoBanner: {
    backgroundColor: '#F0F9FF',
    borderColor: '#BAE6FD',
  },
  text: {
    flex: 1,
    fontSize: 13,
    fontWeight: '600',
    lineHeight: 18,
  },
  errorText: {
    color: '#991B1B',
  },
  successText: {
    color: '#166534',
  },
  infoText: {
    color: '#075985',
  },
});
