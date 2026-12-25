import React, { Suspense, lazy } from 'react';
import { View, ActivityIndicator } from 'react-native';
import { SafeAreaProvider } from 'react-native-safe-area-context';
import { NavigationContainer } from '@react-navigation/native';
import { createNativeStackNavigator } from '@react-navigation/native-stack';
import { RootStackParamList } from './src/types/milo';
import { MiloProvider, useMilo } from './src/context/MiloContext';
import { LoginScreen } from './src/screens/LoginScreen';

const DashboardScreen = lazy(() =>
  import('./src/screens/DashboardScreen').then((m) => ({ default: m.DashboardScreen }))
);
const ManualDriveScreen = lazy(() =>
  import('./src/screens/ManualDriveScreen').then((m) => ({ default: m.ManualDriveScreen }))
);
const SettingsScreen = lazy(() =>
  import('./src/screens/SettingsScreen').then((m) => ({ default: m.SettingsScreen }))
);

const Stack = createNativeStackNavigator<RootStackParamList>();

const LoadingFallback = () => (
  <View style={{ flex: 1, justifyContent: 'center', alignItems: 'center', backgroundColor: '#F1F5F9' }}>
    <ActivityIndicator size="large" color="#0284C7" />
  </View>
);

const AppNavigator = () => {
  const { isAuthenticated } = useMilo();

  return (
    <NavigationContainer>
      <Suspense fallback={<LoadingFallback />}>
        <Stack.Navigator screenOptions={{ headerShown: false }}>
          {!isAuthenticated ? (
            <Stack.Screen name="Login" component={LoginScreen} />
          ) : (
            <>
              <Stack.Screen name="Dashboard" component={DashboardScreen} />
              <Stack.Screen name="ManualDrive" component={ManualDriveScreen} />
              <Stack.Screen name="Settings" component={SettingsScreen} />
            </>
          )}
        </Stack.Navigator>
      </Suspense>
    </NavigationContainer>
  );
};

export default function App() {
  return (
    <SafeAreaProvider>
      <MiloProvider>
        <AppNavigator />
      </MiloProvider>
    </SafeAreaProvider>
  );
}
