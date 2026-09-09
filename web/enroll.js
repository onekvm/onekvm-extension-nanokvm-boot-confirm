(() => {
  const runtime = window.OneKVMPluginUI && window.OneKVMPluginUI.v1
  if (!runtime) return
  runtime.auth && runtime.auth.register && runtime.auth.register('nanokvm-boot-confirm', {
    apiVersion: 1,
    enroll: true,
  })
})()
