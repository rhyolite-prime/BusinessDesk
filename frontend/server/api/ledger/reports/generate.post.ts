import { reportGenerationRequest } from '../../../utils/report-generation-api'

export default defineEventHandler((event) => reportGenerationRequest(event))
