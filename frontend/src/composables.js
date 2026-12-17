import {ref} from 'vue'
import {errorText} from './api'
export function useAction() {
  const busy = ref(false), error = ref(''), uncertain = ref(false)
  let repeat
  async function run(fn, onSuccess, onConflict) {
    if (busy.value)
      return
          busy.value = true;
    error.value = '';
    uncertain.value = false
    repeat = () => run(fn, onSuccess, onConflict)
    try {
      const data = await fn();
      repeat = undefined;
      await onSuccess?.(data);
      return data
    }
    catch (e) {
      error.value = errorText(e);
      uncertain.value = Boolean(e.uncertain);
      if (e.status === 409)
        await onConflict?.(e)
    }
    finally {
      busy.value = false
    }
  }
  return { busy, error, uncertain, run, retry: () => repeat?.() }
}
export function useLoader(fn) {
  const loading = ref(false), loadError = ref('')
  async function load() {
    if (loading.value)
      return
          loading.value = true;
    loadError.value = ''
    try {
      await fn()
    } catch (e) {
      loadError.value = errorText(e)
    } finally {
      loading.value = false
    }
  }
  return { loading, loadError, load }
}
