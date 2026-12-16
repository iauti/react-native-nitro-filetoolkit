import { NitroModules } from 'react-native-nitro-modules'
import type { MediaInspector } from './specs/MediaInspector.nitro'

export const MediaMeta =
  NitroModules.createHybridObject<MediaInspector>('MediaInspector')
