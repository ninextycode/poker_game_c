// import { StrictMode } from 'react'
import { createRoot } from 'react-dom/client'
import HandViewer from "./App/HandViewer/HandViewer";


createRoot(document.getElementById('root')!).render(
    <div>
        <HandViewer/>
    </div>
)
