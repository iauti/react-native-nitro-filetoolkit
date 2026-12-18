// Benchmarks write hundreds of MiB, so they stay out of the default harness run.
export default {
  preset: 'react-native-harness',
  testMatch: ['<rootDir>/src/**/*.bench.ts'],
};
